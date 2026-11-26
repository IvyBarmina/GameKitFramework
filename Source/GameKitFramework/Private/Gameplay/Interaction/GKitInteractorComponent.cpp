#include "Gameplay/Interaction/GKitInteractorComponent.h"

#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Interaction/GKitInteractable.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Input/GKitInputProfile.h"
#include "Input/GKitInputRouterComponent.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitInteractor, Log, All);

namespace
{
bool IsComponentReferenceSet(const FComponentReference& Reference)
{
	return Reference.ComponentProperty != NAME_None
		|| !Reference.PathToComponent.IsEmpty()
		|| Reference.OtherActor.IsValid();
}

FGKitInteractorContext ResolveInteractorContext(
	const FGKitInteractorContext& ProfileContext,
	const FGKitInteractorContext& ComponentContext)
{
	FGKitInteractorContext Result = ProfileContext;
	if (IsComponentReferenceSet(ComponentContext.Trace.SourceComponent))
	{
		Result.Trace.Source = ComponentContext.Trace.Source;
		Result.Trace.SourceComponent = ComponentContext.Trace.SourceComponent;
	}
	if (IsComponentReferenceSet(ComponentContext.ProximityDirect.InteractionOrigin))
	{
		Result.ProximityDirect.InteractionOrigin = ComponentContext.ProximityDirect.InteractionOrigin;
	}
	if (IsComponentReferenceSet(ComponentContext.ProximityHint.InteractionOrigin))
	{
		Result.ProximityHint.InteractionOrigin = ComponentContext.ProximityHint.InteractionOrigin;
	}
	return Result;
}

USceneComponent* ResolveConfiguredComponent(AActor* Owner, const FComponentReference& Reference)
{
	if (!Owner || !IsComponentReferenceSet(Reference))
	{
		return nullptr;
	}
	return Cast<USceneComponent>(Reference.GetComponent(Owner));
}

FVector ResolveConfiguredOrigin(AActor* Owner, const FComponentReference& ComponentReference)
{
	if (!Owner) return FVector::ZeroVector;
	if (USceneComponent* Component = ResolveConfiguredComponent(Owner, ComponentReference);
		IsValid(Component) && Component->GetWorld() == Owner->GetWorld())
	{
		return Component->GetComponentLocation();
	}
	return Owner->GetActorLocation();
}

bool IsFiniteVector(const FVector& Value)
{
	return FMath::IsFinite(Value.X) && FMath::IsFinite(Value.Y) && FMath::IsFinite(Value.Z);
}

bool IsFiniteRotator(const FRotator& Value)
{
	return FMath::IsFinite(Value.Pitch) && FMath::IsFinite(Value.Yaw) && FMath::IsFinite(Value.Roll);
}
}

UGKitInteractorComponent::UGKitInteractorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitInteractorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->ReceiveRestartedDelegate.AddUniqueDynamic(this, &ThisClass::HandlePawnRestarted);
	}
	ActiveContext = IsValid(InteractorProfile)
		? ResolveInteractorContext(InteractorProfile->Context, Context)
		: Context;
	UpdateRefreshTimer();
	RefreshNow();
	OnTraceConfigurationChanged.Broadcast();
}

void UGKitInteractorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->ReceiveRestartedDelegate.RemoveDynamic(this, &ThisClass::HandlePawnRestarted);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	if (UGKitInputRouterComponent* PreviousRouter = InputRouter.Get())
	{
		PreviousRouter->OnWorldInteractionAvailabilityChanged.RemoveDynamic(this, &ThisClass::HandleWorldInteractionAvailabilityChanged);
	}
	RemoveInputBindings();
	InputRouter.Reset();
	TraceViewpointProvider.Unbind();
	TraceViewpointProviderOwner.Reset();
	TraceSourceComponentOverride.Reset();
	TraceSourceComponentOverrideOwner.Reset();
	CancelActiveInputs();
	ClearInteractionState();
	Super::EndPlay(EndPlayReason);
}

bool UGKitInteractorComponent::IsInteractionEnabled() const
{
	return bInteractionEnabled && bWorldInteractionAvailable && !bAwaitingPossessionAfterUnpossess;
}

FVector UGKitInteractorComponent::GetInteractionOriginLocation() const
{
	return ResolveConfiguredOrigin(GetOwner(), ActiveContext.ProximityDirect.InteractionOrigin);
}

USceneComponent* UGKitInteractorComponent::GetTraceSourceComponent() const
{
	if (USceneComponent* Override = TraceSourceComponentOverride.Get()) return Override;
	return ResolveConfiguredComponent(GetOwner(), ActiveContext.Trace.SourceComponent);
}

void UGKitInteractorComponent::SetInteractorProfile(UGKitInteractorProfile* NewProfile)
{
	InteractorProfile = NewProfile;
	ApplyInteractorContext(IsValid(NewProfile)
		? ResolveInteractorContext(NewProfile->Context, Context)
		: Context);
}

void UGKitInteractorComponent::ApplyInteractorContext(const FGKitInteractorContext& NewContext)
{
	CancelActiveInputs();
	ActiveContext = NewContext;
	TraceSourceComponentOverride.Reset();
	TraceSourceComponentOverrideOwner.Reset();
	ActiveContext.Trace.Distance = FMath::Max(0.0f, ActiveContext.Trace.Distance);
	ActiveContext.ProximityDirect.SearchRadius = FMath::Max(0.0f, ActiveContext.ProximityDirect.SearchRadius);
	ActiveContext.ProximityHint.HintRadius = FMath::Max(0.0f, ActiveContext.ProximityHint.HintRadius);
	ActiveContext.RefreshInterval = FMath::Max(0.01f, ActiveContext.RefreshInterval);
	UpdateRefreshTimer();
	if (!ActiveContext.ProximityHint.bEnabled)
	{
		ClearHintCandidates();
	}
	RefreshNow();
	OnTraceConfigurationChanged.Broadcast();
}

void UGKitInteractorComponent::SetTraceEnabled(const bool bEnabled)
{
	if (ActiveContext.Trace.bEnabled == bEnabled) return;
	CancelActiveInputs();
	ActiveContext.Trace.bEnabled = bEnabled;
	RefreshNow();
}

void UGKitInteractorComponent::SetTraceSource(const EGKitInteractionTraceSource Source, USceneComponent* SourceComponent)
{
	if (ActiveContext.Trace.Source != Source || TraceSourceComponentOverride.Get() != SourceComponent)
	{
		CancelActiveInputs();
		ClearResolvedInteractionState();
	}
	ActiveContext.Trace.Source = Source;
	TraceSourceComponentOverride = Source == EGKitInteractionTraceSource::SceneComponent
		&& IsValid(SourceComponent) ? SourceComponent : nullptr;
	TraceSourceComponentOverrideOwner.Reset();
	RefreshNow();
	OnTraceConfigurationChanged.Broadcast();
}

void UGKitInteractorComponent::SetTraceSourceComponentOverride(USceneComponent* SourceComponent)
{
	SetTraceSourceComponentOverride(SourceComponent, nullptr);
}

void UGKitInteractorComponent::SetTraceSourceComponentOverride(USceneComponent* SourceComponent, UObject* OwnerToken)
{
	if (ActiveContext.Trace.Source != EGKitInteractionTraceSource::SceneComponent) return;
	if (IsValid(SourceComponent) && SourceComponent->GetWorld() != GetWorld()) return;
	if (OwnerToken && TraceSourceComponentOverride.IsValid()
		&& TraceSourceComponentOverrideOwner.Get() != OwnerToken) return;
	if (TraceSourceComponentOverride.Get() == SourceComponent) return;
	TraceSourceComponentOverride = IsValid(SourceComponent) ? SourceComponent : nullptr;
	TraceSourceComponentOverrideOwner = OwnerToken;
	RefreshNow();
}

void UGKitInteractorComponent::ClearTraceSourceComponentOverride()
{
	if (!TraceSourceComponentOverride.IsValid()) return;
	TraceSourceComponentOverride.Reset();
	TraceSourceComponentOverrideOwner.Reset();
	RefreshNow();
}

void UGKitInteractorComponent::ClearTraceSourceComponentOverride(UObject* OwnerToken)
{
	if (!OwnerToken || TraceSourceComponentOverrideOwner.Get() != OwnerToken) return;
	ClearTraceSourceComponentOverride();
}

void UGKitInteractorComponent::SetViewpointProvider(FGKitInteractorViewpointProvider Provider, UObject* OwnerToken)
{
	if (!OwnerToken || (TraceViewpointProvider.IsBound() && TraceViewpointProviderOwner.Get() != OwnerToken)) return;
	TraceViewpointProvider = MoveTemp(Provider);
	TraceViewpointProviderOwner = OwnerToken;
}

void UGKitInteractorComponent::ClearViewpointProvider(UObject* OwnerToken)
{
	if (!OwnerToken || TraceViewpointProviderOwner.Get() != OwnerToken) return;
	ClearViewpointProvider();
}

void UGKitInteractorComponent::SetProximityDirectEnabled(const bool bEnabled)
{
	if (ActiveContext.ProximityDirect.bEnabled == bEnabled) return;
	ActiveContext.ProximityDirect.bEnabled = bEnabled;
	RefreshNow();
}

void UGKitInteractorComponent::SetProximityHintEnabled(const bool bEnabled)
{
	if (ActiveContext.ProximityHint.bEnabled == bEnabled) return;
	ActiveContext.ProximityHint.bEnabled = bEnabled;
	if (!bEnabled) ClearHintCandidates();
	RefreshNow();
}

TArray<AActor*> UGKitInteractorComponent::GetNearbyHintCandidates() const
{
	TArray<AActor*> Result;
	Result.Reserve(NearbyHintCandidates.Num());
	for (const TWeakObjectPtr<AActor>& Candidate : NearbyHintCandidates)
	{
		if (Candidate.IsValid()) Result.Add(Candidate.Get());
	}
	return Result;
}

void UGKitInteractorComponent::UpdateRefreshTimer()
{
	if (UWorld* World = GetWorld(); World && World->IsGameWorld() && HasBegunPlay())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
		const float Interval = FMath::Max(0.01f, ActiveContext.RefreshInterval);
		World->GetTimerManager().SetTimer(RefreshTimer, this, &ThisClass::RefreshNow, Interval, true, Interval);
	}
}

void UGKitInteractorComponent::SyncRuntimeSources()
{
	AActor* Owner = GetOwner();
	APlayerController* DesiredController = PointerController.Get();
	if (!bHasExplicitPointerController)
	{
		DesiredController = Cast<APlayerController>(Owner);
		if (!DesiredController)
		{
			if (const APawn* Pawn = Cast<APawn>(Owner))
			{
				DesiredController = Cast<APlayerController>(Pawn->GetController());
			}
		}
		if (DesiredController && !DesiredController->IsLocalController())
		{
			DesiredController = nullptr;
		}
	}

	if (PointerController.Get() != DesiredController)
	{
		const bool bLostController = PointerController.IsValid() && !DesiredController;
		CancelActiveInputs();
		PointerController = DesiredController;
		bAwaitingPossessionAfterUnpossess = bLostController;
		ClearResolvedInteractionState();
	}

	UGKitInputRouterComponent* DesiredRouter = DesiredController
		? DesiredController->FindComponentByClass<UGKitInputRouterComponent>()
		: nullptr;
	UGKitInputRouterComponent* PreviousRouter = InputRouter.Get();
	if (PreviousRouter != DesiredRouter)
	{
		if (PreviousRouter)
		{
			PreviousRouter->OnWorldInteractionAvailabilityChanged.RemoveDynamic(this, &ThisClass::HandleWorldInteractionAvailabilityChanged);
		}
		InputRouter = DesiredRouter;
		if (DesiredRouter)
		{
			DesiredRouter->OnWorldInteractionAvailabilityChanged.AddUniqueDynamic(this, &ThisClass::HandleWorldInteractionAvailabilityChanged);
			SetWorldInteractionAvailable(DesiredRouter->IsWorldInteractionAvailable());
		}
		else if (PreviousRouter)
		{
			// A component used by an NPC or an ordinary PlayerController remains independent of GKit policy.
			SetWorldInteractionAvailable(true);
		}
	}
	SyncInputBindings();
}

void UGKitInteractorComponent::RemoveInputBindings()
{
	if (UEnhancedInputComponent* InputComponent = BoundInputComponent.Get())
	{
		for (const uint32 Handle : InputBindingHandles)
		{
			InputComponent->RemoveBindingByHandle(Handle);
		}
	}
	InputBindingHandles.Reset();
	BoundInputComponent.Reset();
	BoundInputProfile.Reset();
}

void UGKitInteractorComponent::SyncInputBindings(const bool bForceRebind)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	UEnhancedInputComponent* DesiredInput = Pawn ? Cast<UEnhancedInputComponent>(Pawn->InputComponent) : nullptr;
	UGKitInputProfile* DesiredProfile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	if (!bBindProfileInteractionActions || !DesiredInput || !DesiredProfile)
	{
		RemoveInputBindings();
		return;
	}
	if (!bForceRebind && BoundInputComponent.Get() == DesiredInput && BoundInputProfile.Get() == DesiredProfile)
	{
		return;
	}

	RemoveInputBindings();
	const auto BindLane = [this, DesiredInput](UInputAction* Action, const ETriggerEvent Trigger, auto Handler)
	{
		if (Action)
		{
			InputBindingHandles.Add((DesiredInput->BindAction(Action, Trigger, this, Handler)).GetHandle());
		}
	};
	BindLane(DesiredProfile->PrimaryAction.LoadSynchronous(), ETriggerEvent::Started, &ThisClass::HandlePrimaryStarted);
	BindLane(DesiredProfile->PrimaryAction.LoadSynchronous(), ETriggerEvent::Completed, &ThisClass::HandlePrimaryEnded);
	BindLane(DesiredProfile->PrimaryAction.LoadSynchronous(), ETriggerEvent::Canceled, &ThisClass::HandlePrimaryEnded);
	BindLane(DesiredProfile->SecondaryAction.LoadSynchronous(), ETriggerEvent::Started, &ThisClass::HandleSecondaryStarted);
	BindLane(DesiredProfile->SecondaryAction.LoadSynchronous(), ETriggerEvent::Completed, &ThisClass::HandleSecondaryEnded);
	BindLane(DesiredProfile->SecondaryAction.LoadSynchronous(), ETriggerEvent::Canceled, &ThisClass::HandleSecondaryEnded);
	BindLane(DesiredProfile->CursorPrimaryAction.LoadSynchronous(), ETriggerEvent::Started, &ThisClass::HandleCursorPrimaryStarted);
	BindLane(DesiredProfile->CursorPrimaryAction.LoadSynchronous(), ETriggerEvent::Completed, &ThisClass::HandleCursorPrimaryEnded);
	BindLane(DesiredProfile->CursorPrimaryAction.LoadSynchronous(), ETriggerEvent::Canceled, &ThisClass::HandleCursorPrimaryEnded);
	BindLane(DesiredProfile->CursorSecondaryAction.LoadSynchronous(), ETriggerEvent::Started, &ThisClass::HandleCursorSecondaryStarted);
	BindLane(DesiredProfile->CursorSecondaryAction.LoadSynchronous(), ETriggerEvent::Completed, &ThisClass::HandleCursorSecondaryEnded);
	BindLane(DesiredProfile->CursorSecondaryAction.LoadSynchronous(), ETriggerEvent::Canceled, &ThisClass::HandleCursorSecondaryEnded);
	BoundInputComponent = DesiredInput;
	BoundInputProfile = DesiredProfile;
	UE_LOG(LogGKitInteractor, Log,
		TEXT("[InputBindings][Frame=%llu] Pawn=%s Input=%s/%p Profile=%s Router=%s WorldInteraction=%d Bindings=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(DesiredInput), static_cast<const void*>(DesiredInput),
		*GetNameSafe(DesiredProfile), *GetNameSafe(InputRouter.Get()),
		!InputRouter.IsValid() || InputRouter->IsWorldInteractionAvailable(), InputBindingHandles.Num());
}

void UGKitInteractorComponent::HandlePawnRestarted(APawn* Pawn)
{
	if (Pawn == GetOwner())
	{
		bLogNextInteractionInput = true;
		UEnhancedInputComponent* PreviousInput = BoundInputComponent.Get();
		UGKitInputProfile* PreviousProfile = BoundInputProfile.Get();
		// PawnClientRestart creates/rebinds InputComponent after same-Pawn Possess. Re-resolve now
		// rather than waiting for the periodic targeting refresh to notice the replacement.
		RefreshNow();
		// A repeated Possess may retain the same InputComponent pointer even though Pawn setup
		// cleared its action bindings. Rebind our owned actions in that case; never clear other owners.
		if (PreviousInput == BoundInputComponent.Get() && PreviousProfile == BoundInputProfile.Get())
		{
			SyncInputBindings(true);
		}
		UE_LOG(LogGKitInteractor, Log,
			TEXT("[PawnRestarted][Frame=%llu] Pawn=%s Input=%s/%p BoundInput=%s/%p Profile=%s Bindings=%d Router=%s WorldInteraction=%d Enabled=%d TraceEnabled=%d TraceSource=%d TraceComponent=%s TraceAvailable=%d TraceCandidate=%s TargetingCandidate=%s Focus=%s Current=%s ViewpointBound=%d"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(Pawn->InputComponent), static_cast<const void*>(Pawn->InputComponent),
			*GetNameSafe(BoundInputComponent.Get()), static_cast<const void*>(BoundInputComponent.Get()), *GetNameSafe(BoundInputProfile.Get()),
			InputBindingHandles.Num(), *GetNameSafe(InputRouter.Get()), !InputRouter.IsValid() || InputRouter->IsWorldInteractionAvailable(),
			IsInteractionEnabled(), ActiveContext.Trace.bEnabled, static_cast<int32>(ActiveContext.Trace.Source),
			*GetNameSafe(GetTraceSourceComponent()), IsTraceSourceAvailable(), *GetNameSafe(TraceCandidate.Get()),
			*GetNameSafe(TargetingCandidate.Get()), *GetNameSafe(FocusedTarget.Get()), *GetNameSafe(CurrentTarget.Get()),
			TraceViewpointProvider.IsBound());
	}
}

void UGKitInteractorComponent::LogInteractionInputOnce(const TCHAR* InputName)
{
	if (!bLogNextInteractionInput) return;
	bLogNextInteractionInput = false;
	UE_LOG(LogGKitInteractor, Log,
		TEXT("[%sInput][Frame=%llu] Pawn=%s Input=%s/%p BoundInput=%s/%p Profile=%s Bindings=%d Router=%s WorldInteraction=%d Enabled=%d TraceAvailable=%d TraceComponent=%s Candidate=%s Current=%s"),
		InputName, static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetOwner()),
		*GetNameSafe(Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->InputComponent : nullptr),
		static_cast<const void*>(Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->InputComponent : nullptr),
		*GetNameSafe(BoundInputComponent.Get()), static_cast<const void*>(BoundInputComponent.Get()), *GetNameSafe(BoundInputProfile.Get()),
		InputBindingHandles.Num(), *GetNameSafe(InputRouter.Get()),
		!InputRouter.IsValid() || InputRouter->IsWorldInteractionAvailable(), IsInteractionEnabled(), IsTraceSourceAvailable(),
		*GetNameSafe(GetTraceSourceComponent()), *GetNameSafe(TargetingCandidate.Get()), *GetNameSafe(CurrentTarget.Get()));
}

void UGKitInteractorComponent::HandlePrimaryStarted() { LogInteractionInputOnce(TEXT("Primary")); PressPrimary(); }
void UGKitInteractorComponent::HandlePrimaryEnded() { ReleasePrimary(); }
void UGKitInteractorComponent::HandleSecondaryStarted() { LogInteractionInputOnce(TEXT("Secondary")); PressSecondary(); }
void UGKitInteractorComponent::HandleSecondaryEnded() { ReleaseSecondary(); }
void UGKitInteractorComponent::HandleCursorPrimaryStarted() { LogInteractionInputOnce(TEXT("CursorPrimary")); PressCursorPrimary(); }
void UGKitInteractorComponent::HandleCursorPrimaryEnded() { ReleaseCursorPrimary(); }
void UGKitInteractorComponent::HandleCursorSecondaryStarted() { LogInteractionInputOnce(TEXT("CursorSecondary")); PressCursorSecondary(); }
void UGKitInteractorComponent::HandleCursorSecondaryEnded() { ReleaseCursorSecondary(); }

void UGKitInteractorComponent::SetWorldInteractionAvailable(const bool bAvailable)
{
	if (bWorldInteractionAvailable == bAvailable)
	{
		return;
	}

	bWorldInteractionAvailable = bAvailable;
	if (!bWorldInteractionAvailable)
	{
		CancelActiveInputs();
		ClearInteractionState();
	}
	else if (!bIsRefreshing)
	{
		RefreshNow();
	}
}

void UGKitInteractorComponent::HandleWorldInteractionAvailabilityChanged(const bool bAvailable)
{
	SetWorldInteractionAvailable(bAvailable);
}

void UGKitInteractorComponent::SetPointerController(APlayerController* Controller)
{
	// An explicit null leaves this interactor available to externally supplied targeting without
	// silently adopting the owning Pawn's cursor controller.
	bHasExplicitPointerController = true;
	if (PointerController.Get() != Controller) CancelActiveInputs();
	PointerController = Controller;
	bAwaitingPossessionAfterUnpossess = false;
	ClearResolvedInteractionState();
	SyncRuntimeSources();
	RefreshNow();
}

void UGKitInteractorComponent::SetPointerTargetingEnabled(const bool bEnabled)
{
	if (ActiveContext.Trace.Source != EGKitInteractionTraceSource::Cursor)
	{
		return;
	}
	SetTraceEnabled(bEnabled);
}

void UGKitInteractorComponent::SetInteractionEnabled(const bool bEnabled)
{
	if (bInteractionEnabled == bEnabled)
	{
		if (!bEnabled)
		{
			CancelActiveInputs();
			ClearInteractionState();
		}
		return;
	}

	bInteractionEnabled = bEnabled;
	if (!bInteractionEnabled)
	{
		CancelActiveInputs();
		ClearInteractionState();
	}
	else
	{
		RefreshNow();
	}
}

void UGKitInteractorComponent::SetTargetingCandidate(AActor* Candidate)
{
	if (!IsInteractionEnabled() || !ResolveInteractableProvider(Candidate))
	{
		ExternalTargetingCandidate.Reset();
		if (!ActiveContext.Trace.bEnabled)
		{
			TargetingCandidate.Reset();
		}
		RefreshNow();
		return;
	}
	ExternalTargetingCandidate = Candidate;
	if (!ActiveContext.Trace.bEnabled)
	{
		TargetingCandidate = Candidate;
	}
	RefreshNow();
}

void UGKitInteractorComponent::ClearTargetingCandidate()
{
	ExternalTargetingCandidate.Reset();
	if (!ActiveContext.Trace.bEnabled)
	{
		TargetingCandidate.Reset();
	}
	RefreshNow();
}

void UGKitInteractorComponent::UpdateTraceTargetingCandidate()
{
	AActor* PreviousTraceCandidate = TraceCandidate.Get();
	AActor* PreviousTargetingCandidate = TargetingCandidate.Get();
	bool bTraceSourceAvailable = false;
	if (ActiveContext.Trace.bEnabled)
	{
		AActor* Candidate = ResolveTraceActor();
		TraceCandidate = ResolveInteractableProvider(Candidate) ? Candidate : nullptr;
		// An available Trace source owns the candidate, including a miss. An unavailable source
		// leaves the public external targeting seam usable for NPCs and non-pointer controllers.
		bTraceSourceAvailable = IsTraceSourceAvailable();
		TargetingCandidate = TraceCandidate.IsValid() || bTraceSourceAvailable
			? TraceCandidate
			: ExternalTargetingCandidate;
	}
	else
	{
		TraceCandidate.Reset();
		TargetingCandidate = ExternalTargetingCandidate;
	}
	if (PreviousTraceCandidate != TraceCandidate.Get() || PreviousTargetingCandidate != TargetingCandidate.Get())
	{
		UE_LOG(LogGKitInteractor, Log,
			TEXT("[TraceTargetChanged][Frame=%llu] Pawn=%s Enabled=%d Source=%d Available=%d Component=%s ViewpointBound=%d TraceCandidate=%s TargetingCandidate=%s ExternalCandidate=%s"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetOwner()), ActiveContext.Trace.bEnabled,
			static_cast<int32>(ActiveContext.Trace.Source), bTraceSourceAvailable, *GetNameSafe(GetTraceSourceComponent()),
			TraceViewpointProvider.IsBound(), *GetNameSafe(TraceCandidate.Get()), *GetNameSafe(TargetingCandidate.Get()),
			*GetNameSafe(ExternalTargetingCandidate.Get()));
	}
}

bool UGKitInteractorComponent::IsTraceSourceAvailable() const
{
	switch (ActiveContext.Trace.Source)
	{
	case EGKitInteractionTraceSource::Cursor:
		{
			const APlayerController* Controller = PointerController.Get();
			return Controller && Controller->IsLocalController();
		}
	case EGKitInteractionTraceSource::PlayerView:
		{
			FVector Location;
			FRotator Rotation;
			APlayerController* Controller = nullptr;
			return GetPlayerViewpoint(Location, Rotation, Controller);
		}
	case EGKitInteractionTraceSource::SceneComponent:
		{
			if (TraceViewpointProvider.IsBound())
			{
				FVector Location;
				FRotator Rotation;
				if (TraceViewpointProvider.Execute(Location, Rotation)
					&& !Location.ContainsNaN() && !Rotation.ContainsNaN())
				{
					return true;
				}
			}

			USceneComponent* SourceComponent = GetTraceSourceComponent();
			const UWorld* World = GetWorld();
			return World && IsValid(SourceComponent) && SourceComponent->GetWorld() == World;
		}
	default:
		return false;
	}
}

AActor* UGKitInteractorComponent::ResolveTraceActor() const
{
	if (!ActiveContext.Trace.bEnabled || ActiveContext.Trace.Distance <= 0.0f)
	{
		return nullptr;
	}
	switch (ActiveContext.Trace.Source)
	{
	case EGKitInteractionTraceSource::Cursor:
		return ResolveCursorActor();
	case EGKitInteractionTraceSource::SceneComponent:
		return ResolveComponentTraceActor();
	case EGKitInteractionTraceSource::PlayerView:
		// This authored source owns its viewpoint. Ignore any legacy TraceSync provider/component override.
		return ResolvePlayerViewActor();
	default:
		return nullptr;
	}
}

AActor* UGKitInteractorComponent::ResolveCursorActor() const
{
	const APlayerController* PC = PointerController.Get();
	if (!ActiveContext.Trace.bEnabled || ActiveContext.Trace.Source != EGKitInteractionTraceSource::Cursor
		|| !PC || !PC->IsLocalController()) return nullptr;

	FHitResult Hit;
	const bool bHit = PC->GetHitResultUnderCursor(ActiveContext.Trace.CollisionChannel, false, Hit);
	if (ActiveContext.Trace.bDebugDrawTrace)
	{
		DrawDebugTrace(Hit.TraceStart, Hit.TraceEnd, bHit ? &Hit : nullptr);
	}
	if (!bHit)
	{
		return nullptr;
	}

	AActor* HitActor = Hit.GetActor();
	if (!IsValid(HitActor))
	{
		return nullptr;
	}

	return FVector::Dist(GetInteractionOriginLocation(), GetTargetInteractionLocation(HitActor)) <= ActiveContext.Trace.Distance
		? HitActor
		: nullptr;
}

AActor* UGKitInteractorComponent::ResolveComponentTraceActor() const
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!World || !Owner)
	{
		return nullptr;
	}

	FVector Start = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;
	USceneComponent* SourceComponent = GetTraceSourceComponent();
	bool bHasViewpoint = false;
	if (TraceViewpointProvider.IsBound())
	{
		FRotator ViewRotation;
		bHasViewpoint = TraceViewpointProvider.Execute(Start, ViewRotation)
			&& !Start.ContainsNaN() && !ViewRotation.ContainsNaN();
		if (bHasViewpoint) Direction = ViewRotation.Vector();
	}
	if (!bHasViewpoint)
	{
		if (!IsValid(SourceComponent) || SourceComponent->GetWorld() != World) return nullptr;
		Start = SourceComponent->GetComponentLocation();
		Direction = SourceComponent->GetForwardVector();
	}
	return ResolveWorldTraceActor(Start, Direction, SourceComponent);
}

AActor* UGKitInteractorComponent::ResolvePlayerViewActor() const
{
	FVector Start;
	FRotator ViewRotation;
	APlayerController* Controller = nullptr;
	if (!GetPlayerViewpoint(Start, ViewRotation, Controller)) return nullptr;
	return ResolveWorldTraceActor(Start, ViewRotation.Vector(), nullptr, Controller->GetViewTarget());
}

bool UGKitInteractorComponent::GetPlayerViewpoint(FVector& OutLocation, FRotator& OutRotation,
	APlayerController*& OutController) const
{
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	OutController = nullptr;

	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	APlayerController* Controller = IsValid(OwnerPawn)
		? Cast<APlayerController>(OwnerPawn->GetController())
		: nullptr;
	if (!IsValid(Controller) || !Controller->IsLocalController()
		|| Controller->GetPawn() != OwnerPawn || Controller->GetWorld() != GetWorld())
	{
		return false;
	}

	Controller->GetPlayerViewPoint(OutLocation, OutRotation);
	if (!IsFiniteVector(OutLocation) || !IsFiniteRotator(OutRotation))
	{
		OutLocation = FVector::ZeroVector;
		OutRotation = FRotator::ZeroRotator;
		return false;
	}

	OutController = Controller;
	return true;
}

AActor* UGKitInteractorComponent::ResolveWorldTraceActor(const FVector& Start, const FVector& Direction,
	USceneComponent* SourceComponent, AActor* AdditionalIgnoredActor) const
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!World || !IsValid(Owner) || !IsFiniteVector(Start) || !IsFiniteVector(Direction)) return nullptr;
	const FVector End = Start + Direction * ActiveContext.Trace.Distance;
	if (!IsFiniteVector(End)) return nullptr;

	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GKitInteractionTrace), false, Owner);
	if (AActor* SourceOwner = SourceComponent ? SourceComponent->GetOwner() : nullptr; SourceOwner && SourceOwner != Owner)
	{
		QueryParams.AddIgnoredActor(SourceOwner);
	}
	if (IsValid(AdditionalIgnoredActor) && AdditionalIgnoredActor != Owner
		&& (!SourceComponent || AdditionalIgnoredActor != SourceComponent->GetOwner()))
	{
		QueryParams.AddIgnoredActor(AdditionalIgnoredActor);
	}
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ActiveContext.Trace.CollisionChannel, QueryParams);
	if (ActiveContext.Trace.bDebugDrawTrace)
	{
		DrawDebugTrace(Start, End, bHit ? &Hit : nullptr);
	}
	if (!bHit)
	{
		return nullptr;
	}
	AActor* HitActor = Hit.GetActor();
	return IsValid(HitActor) ? HitActor : nullptr;
}

void UGKitInteractorComponent::DrawDebugTrace(const FVector& Start, const FVector& End, const FHitResult* Hit) const
{
	UWorld* World = GetWorld();
	if (!World || !IsFiniteVector(Start) || !IsFiniteVector(End) || Start.Equals(End, KINDA_SMALL_NUMBER))
	{
		return;
	}

	const float Duration = FMath::Max(0.1f, ActiveContext.RefreshInterval * 1.5f);
	const FColor TraceColor = Hit ? FColor::Green : FColor::Red;
	DrawDebugLine(World, Start, End, TraceColor, false, Duration, 0, 1.0f);
	if (Hit && Hit->bBlockingHit && IsFiniteVector(Hit->ImpactPoint))
	{
		DrawDebugPoint(World, Hit->ImpactPoint, 8.0f, FColor::Yellow, false, Duration);
	}
}

UObject* UGKitInteractorComponent::ResolveInteractableProvider(AActor* Candidate)
{
	if (!IsValid(Candidate))
	{
		return nullptr;
	}

	// An Actor implementation always wins over component providers, matching the CG provider rule.
	if (Candidate->GetClass()->ImplementsInterface(UGKitInteractable::StaticClass()))
	{
		return Candidate;
	}

	TInlineComponentArray<UActorComponent*> Components;
	Candidate->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (IsValid(Component) && Component->GetClass()->ImplementsInterface(UGKitInteractable::StaticClass()))
		{
			return Component;
		}
	}
	return nullptr;
}

bool UGKitInteractorComponent::GetProfile(AActor* Candidate, FGKitInteractionProfile& OutProfile) const
{
	OutProfile = FGKitInteractionProfile();
	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (!Provider)
	{
		return false;
	}
	if (Provider->GetClass()->ImplementsInterface(UGKitInteractableContext::StaticClass()))
	{
		IGKitInteractableContext::Execute_GetInteractionProfile(Provider, GetOwner(), OutProfile);
	}
	return true;
}

FVector UGKitInteractorComponent::GetTargetInteractionLocation(AActor* Candidate) const
{
	if (!IsValid(Candidate))
	{
		return FVector::ZeroVector;
	}

	FGKitInteractionProfile Profile;
	if (GetProfile(Candidate, Profile))
	{
		return ResolveConfiguredOrigin(Candidate, Profile.InteractionOrigin);
	}
	return Candidate->GetActorLocation();
}

void UGKitInteractorComponent::ClearInteractionState()
{
	ExternalTargetingCandidate.Reset();
	ClearResolvedInteractionState();
	ClearHintCandidates();
	BroadcastPresentationIfChanged();
}

void UGKitInteractorComponent::ClearResolvedInteractionState()
{
	TargetingCandidate.Reset();
	TraceCandidate.Reset();
	SetFocusedTarget(nullptr);
	SetCurrentTarget(nullptr);
	BroadcastPresentationIfChanged();
}

AActor* UGKitInteractorComponent::ResolveProximityActor() const
{
	if (!ActiveContext.ProximityDirect.bEnabled || ActiveContext.ProximityDirect.SearchRadius <= 0.0f)
	{
		return nullptr;
	}

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return nullptr;
	}

	const FVector Origin = GetInteractionOriginLocation();
	TArray<FOverlapResult> Overlaps;
	const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::AllObjects);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GKitInteractionProximity), false, Owner);
	if (!World->OverlapMultiByObjectType(
		Overlaps,
		Origin,
		FQuat::Identity,
		Objects,
		FCollisionShape::MakeSphere(ActiveContext.ProximityDirect.SearchRadius),
		Params))
	{
		return nullptr;
	}

	AActor* Best = nullptr;
	float BestDistanceSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!ResolveInteractableProvider(Candidate) || !HasAvailableDirectAction(Candidate))
		{
			continue;
		}

		const float DistanceSq = FVector::DistSquared(Origin, GetTargetInteractionLocation(Candidate));
		if (DistanceSq < BestDistanceSq)
		{
			Best = Candidate;
			BestDistanceSq = DistanceSq;
		}
	}
	return Best;
}

void UGKitInteractorComponent::UpdateHintCandidates()
{
	if (!ActiveContext.ProximityHint.bEnabled || !IsInteractionEnabled() || ActiveContext.ProximityHint.HintRadius <= 0.0f)
	{
		ClearHintCandidates();
		return;
	}

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		ClearHintCandidates();
		return;
	}

	const FVector Origin = ResolveConfiguredOrigin(Owner, ActiveContext.ProximityHint.InteractionOrigin);
	TArray<FOverlapResult> Overlaps;
	const FCollisionObjectQueryParams ObjectTypes(FCollisionObjectQueryParams::AllObjects);
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GKitInteractionHint), false, Owner);
	World->OverlapMultiByObjectType(
		Overlaps,
		Origin,
		FQuat::Identity,
		ObjectTypes,
		FCollisionShape::MakeSphere(ActiveContext.ProximityHint.HintRadius),
		QueryParams);

	TSet<TWeakObjectPtr<AActor>> NewCandidates;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (Candidate != Owner && IsValid(Candidate) && HasHintFeature(Candidate))
		{
			NewCandidates.Add(Candidate);
		}
	}

	bool bSetChanged = false;
	for (auto It = NearbyHintCandidates.CreateIterator(); It; ++It)
	{
		AActor* Previous = It->Get();
		if (!Previous || !NewCandidates.Contains(*It))
		{
			if (Previous)
			{
				Previous->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleHintActorDestroyed);
				OnHintExited.Broadcast(Previous);
			}
			It.RemoveCurrent();
			bSetChanged = true;
		}
	}
	for (const TWeakObjectPtr<AActor>& CandidateRef : NewCandidates)
	{
		AActor* Candidate = CandidateRef.Get();
		if (Candidate && !NearbyHintCandidates.Contains(CandidateRef))
		{
			NearbyHintCandidates.Add(CandidateRef);
			Candidate->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleHintActorDestroyed);
			OnHintEntered.Broadcast(Candidate);
			bSetChanged = true;
		}
	}
	if (bSetChanged)
	{
		OnNearbyHintCandidatesChanged.Broadcast(GetNearbyHintCandidates());
	}
}

void UGKitInteractorComponent::ClearHintCandidates()
{
	TArray<TWeakObjectPtr<AActor>> ActiveHintCandidates;
	ActiveHintCandidates.Reserve(HintPresentationCandidates.Num());
	for (const TWeakObjectPtr<AActor>& Candidate : HintPresentationCandidates)
	{
		ActiveHintCandidates.Add(Candidate);
	}
	for (const TWeakObjectPtr<AActor>& CandidateRef : ActiveHintCandidates)
	{
		if (AActor* Candidate = CandidateRef.Get())
		{
			SetHintPresentationActive(Candidate, false);
		}
		else
		{
			HintPresentationCandidates.Remove(CandidateRef);
		}
	}
	if (NearbyHintCandidates.IsEmpty()) return;
	for (const TWeakObjectPtr<AActor>& CandidateRef : NearbyHintCandidates)
	{
		if (AActor* Candidate = CandidateRef.Get())
		{
			Candidate->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleHintActorDestroyed);
			OnHintExited.Broadcast(Candidate);
		}
	}
	NearbyHintCandidates.Reset();
	OnNearbyHintCandidatesChanged.Broadcast(GetNearbyHintCandidates());
}

void UGKitInteractorComponent::HandleHintActorDestroyed(AActor* DestroyedActor)
{
	const TWeakObjectPtr<AActor> DestroyedRef(DestroyedActor);
	HintPresentationCandidates.Remove(DestroyedRef);
	if (NearbyHintCandidates.Remove(DestroyedRef) > 0)
	{
		OnHintExited.Broadcast(DestroyedActor);
		OnNearbyHintCandidatesChanged.Broadcast(GetNearbyHintCandidates());
	}
}

bool UGKitInteractorComponent::FindAction(const TArray<FGKitInteractionAction>& Actions, const EGKitInteractionSlot Slot, FGKitInteractionAction& OutAction)
{
	for (const FGKitInteractionAction& Action : Actions)
	{
		if (Action.Slot == Slot)
		{
			OutAction = Action;
			return true;
		}
	}
	return false;
}

bool UGKitInteractorComponent::IsInDirectReach(AActor* Candidate, const bool bIgnoreRange) const
{
	FGKitInteractionProfile Profile;
	if (!GetProfile(Candidate, Profile) || Profile.Proximity == 0.0f) return false;
	if (bIgnoreRange) return true;

	const float Distance = FVector::Dist(GetInteractionOriginLocation(), ResolveConfiguredOrigin(Candidate, Profile.InteractionOrigin));
	if (Profile.Proximity > 0.0f) return Distance <= Profile.Proximity;

	// A negative object Proximity delegates the geometric reach to each authored Direct action.
	if (UObject* Provider = ResolveInteractableProvider(Candidate))
	{
		TArray<FGKitInteractionAction> Actions;
		IGKitInteractable::Execute_GetInteractionActions(Provider, GetOwner(), Actions);
		for (const FGKitInteractionAction& Action : Actions)
		{
			if (Distance <= Action.RequiredRange) return true;
		}
	}
	return false;
}

bool UGKitInteractorComponent::HasAvailableDirectAction(AActor* Candidate, const bool bIgnoreRange) const
{
	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (!Provider || !IsInDirectReach(Candidate, bIgnoreRange)) return false;
	TArray<FGKitInteractionAction> Actions;
	IGKitInteractable::Execute_GetInteractionActions(Provider, GetOwner(), Actions);
	const float Distance = FVector::Dist(GetInteractionOriginLocation(), GetTargetInteractionLocation(Candidate));
	for (const FGKitInteractionAction& Action : Actions)
	{
		if (Action.bAvailable && (bIgnoreRange || Distance <= Action.RequiredRange))
		{
			return true;
		}
	}
	return false;
}

bool UGKitInteractorComponent::ShouldUseRemote(AActor* Candidate) const
{
	if (!IsValid(Candidate) || IsInDirectReach(Candidate)) return false;
	if (ActiveContext.Trace.bEnabled && TraceCandidate.Get() == Candidate)
	{
		return ActiveContext.Trace.bHandleOutOfProximityAsRemote;
	}
	return true;
}

bool UGKitInteractorComponent::HasFocusFeature(AActor* Candidate) const
{
	FGKitInteractionProfile Profile;
	return GetProfile(Candidate, Profile) && Profile.bFocus;
}

bool UGKitInteractorComponent::HasHintFeature(AActor* Candidate) const
{
	FGKitInteractionProfile Profile;
	return GetProfile(Candidate, Profile) && Profile.bHint;
}

bool UGKitInteractorComponent::GetRemoteActions(AActor* Candidate, TArray<FGKitInteractionAction>& OutActions) const
{
	OutActions.Reset();
	if (!ShouldUseRemote(Candidate))
	{
		return false;
	}

	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (!Provider || !Provider->GetClass()->ImplementsInterface(UGKitInteractableContext::StaticClass()))
	{
		return false;
	}

	FGKitInteractionProfile Profile;
	if (!GetProfile(Candidate, Profile) || !Profile.bRemote)
	{
		return false;
	}

	IGKitInteractableContext::Execute_GetRemoteInteractionActions(Provider, GetOwner(), OutActions);
	return OutActions.Num() > 0;
}

bool UGKitInteractorComponent::HasAvailableRemoteAction(AActor* Candidate) const
{
	TArray<FGKitInteractionAction> Actions;
	if (!GetRemoteActions(Candidate, Actions))
	{
		return false;
	}
	for (const FGKitInteractionAction& Action : Actions)
	{
		if (Action.bAvailable)
		{
			return true;
		}
	}
	return false;
}

bool UGKitInteractorComponent::IsRemoteSlotAvailable(AActor* Candidate, const EGKitInteractionSlot Slot, FGKitInteractionAction* OutAction) const
{
	TArray<FGKitInteractionAction> Actions;
	if (!GetRemoteActions(Candidate, Actions))
	{
		return false;
	}

	FGKitInteractionAction Action;
	if (!FindAction(Actions, Slot, Action) || !Action.bAvailable)
	{
		return false;
	}
	if (OutAction)
	{
		*OutAction = Action;
	}
	return true;
}

void UGKitInteractorComponent::NotifyProviderFocus(AActor* Candidate, const bool bFocused) const
{
	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (Provider && Provider->GetClass()->ImplementsInterface(UGKitInteractableContext::StaticClass()))
	{
		IGKitInteractableContext::Execute_NotifyInteractionFocusChanged(Provider, GetOwner(), bFocused);
	}
}

void UGKitInteractorComponent::NotifyProviderHint(AActor* Candidate, const bool bHinted) const
{
	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (Provider && Provider->GetClass()->ImplementsInterface(UGKitInteractableContext::StaticClass()))
	{
		IGKitInteractableContext::Execute_NotifyInteractionHintChanged(Provider, GetOwner(), bHinted);
	}
}

void UGKitInteractorComponent::SetHintPresentationActive(AActor* Candidate, const bool bActive)
{
	if (!IsValid(Candidate)) return;

	const TWeakObjectPtr<AActor> CandidateRef(Candidate);
	if (bActive)
	{
		if (NearbyHintCandidates.Contains(CandidateRef) && !HintPresentationCandidates.Contains(CandidateRef))
		{
			HintPresentationCandidates.Add(CandidateRef);
			NotifyProviderHint(Candidate, true);
		}
	}
	else if (HintPresentationCandidates.Remove(CandidateRef) > 0)
	{
		NotifyProviderHint(Candidate, false);
	}
}

void UGKitInteractorComponent::UpdateHintPresentation()
{
	TSet<TWeakObjectPtr<AActor>> DesiredCandidates;
	if (ActiveContext.ProximityHint.bEnabled && IsInteractionEnabled())
	{
		for (const TWeakObjectPtr<AActor>& CandidateRef : NearbyHintCandidates)
		{
			AActor* Candidate = CandidateRef.Get();
			if (Candidate && HasHintFeature(Candidate)
				&& !(ActiveContext.ProximityHint.bHideHintWhenFocused && FocusedTarget.Get() == Candidate))
			{
				DesiredCandidates.Add(CandidateRef);
			}
		}
	}

	TArray<TWeakObjectPtr<AActor>> PreviousCandidates;
	for (const TWeakObjectPtr<AActor>& CandidateRef : HintPresentationCandidates)
	{
		if (!DesiredCandidates.Contains(CandidateRef)) PreviousCandidates.Add(CandidateRef);
	}
	for (const TWeakObjectPtr<AActor>& CandidateRef : PreviousCandidates)
	{
		if (AActor* Candidate = CandidateRef.Get())
		{
			SetHintPresentationActive(Candidate, false);
		}
		else
		{
			HintPresentationCandidates.Remove(CandidateRef);
		}
	}

	for (const TWeakObjectPtr<AActor>& CandidateRef : DesiredCandidates)
	{
		SetHintPresentationActive(CandidateRef.Get(), true);
	}
}

void UGKitInteractorComponent::SetFocusedTarget(AActor* NewTarget)
{
	if (NewTarget && !HasFocusFeature(NewTarget))
	{
		NewTarget = nullptr;
	}

	AActor* PreviousTarget = FocusedTarget.Get();
	FGKitInteractionProfile Profile;
	const bool bHasProfile = GetProfile(NewTarget, Profile);
	const FText FocusName = bHasProfile ? Profile.DisplayName : FText::GetEmpty();
	const bool bRemoteAvailable = NewTarget && HasAvailableRemoteAction(NewTarget);
	const bool bTargetChanged = PreviousTarget != NewTarget;
	const bool bStateChanged = !FocusName.EqualTo(LastFocusName) || bRemoteAvailable != bLastRemoteAvailable;

	if (bTargetChanged && PreviousTarget)
	{
		NotifyProviderFocus(PreviousTarget, false);
	}
	FocusedTarget = NewTarget;
	if (bTargetChanged && NewTarget)
	{
		if (ActiveContext.ProximityHint.bHideHintWhenFocused)
		{
			SetHintPresentationActive(NewTarget, false);
		}
		NotifyProviderFocus(NewTarget, true);
	}

	if (bTargetChanged || bStateChanged)
	{
		LastFocusName = FocusName;
		bLastRemoteAvailable = bRemoteAvailable;
		OnFocusChanged.Broadcast(NewTarget, FocusName, NewTarget != nullptr, bRemoteAvailable);
		BroadcastPresentationIfChanged();
	}
}

void UGKitInteractorComponent::SetCurrentTarget(AActor* NewTarget)
{
	CurrentTarget = NewTarget;
	CurrentActions.Reset();

	FGKitInteractionProfile Profile;
	const bool bHasProfile = GetProfile(NewTarget, Profile);
	if (UObject* Provider = ResolveInteractableProvider(NewTarget))
	{
		IGKitInteractable::Execute_GetInteractionActions(Provider, GetOwner(), CurrentActions);
	}

	FGKitInteractionAction PrimaryAction;
	FGKitInteractionAction SecondaryAction;
	const bool bShowPrompts = !bHasProfile || !Profile.bHidePrompts;
	FText PrimaryLabel = bShowPrompts && FindAction(CurrentActions, EGKitInteractionSlot::Primary, PrimaryAction) && PrimaryAction.bAvailable
		? PrimaryAction.Label
		: FText::GetEmpty();
	FText SecondaryLabel = bShowPrompts && FindAction(CurrentActions, EGKitInteractionSlot::Secondary, SecondaryAction) && SecondaryAction.bAvailable
		? SecondaryAction.Label
		: FText::GetEmpty();
	AActor* PresentedTarget = NewTarget;

	// A focus-only or remotely actionable targeting candidate outranks nearby prompt fallback.
	if (!NewTarget)
	{
		AActor* Candidate = TargetingCandidate.Get();
		FGKitInteractionProfile CandidateProfile;
		const bool bHasCandidateProfile = GetProfile(Candidate, CandidateProfile);
		const bool bCandidateFocus = bHasCandidateProfile && CandidateProfile.bFocus;
		const bool bCandidateRemote = HasAvailableRemoteAction(Candidate);
		if (bCandidateFocus || bCandidateRemote)
		{
			PresentedTarget = Candidate;
			if (bCandidateRemote && (!bHasCandidateProfile || !CandidateProfile.bHidePrompts))
			{
				FGKitInteractionAction RemotePrimary;
				FGKitInteractionAction RemoteSecondary;
				if (IsRemoteSlotAvailable(Candidate, EGKitInteractionSlot::Primary, &RemotePrimary))
				{
					PrimaryLabel = RemotePrimary.Label;
				}
				if (IsRemoteSlotAvailable(Candidate, EGKitInteractionSlot::Secondary, &RemoteSecondary))
				{
					SecondaryLabel = RemoteSecondary.Label;
				}
			}
		}
	}

	const bool bPresentedTargetChanged = PromptTarget.Get() != PresentedTarget;
	const bool bPromptChanged = !PrimaryLabel.EqualTo(LastPrimaryLabel) || !SecondaryLabel.EqualTo(LastSecondaryLabel);
	PromptTarget = PresentedTarget;
	if (bPresentedTargetChanged || bPromptChanged)
	{
		LastPrimaryLabel = PrimaryLabel;
		LastSecondaryLabel = SecondaryLabel;
		OnTargetChanged.Broadcast(PresentedTarget, PrimaryLabel, SecondaryLabel);
	}
	BroadcastPresentationIfChanged();
}

void UGKitInteractorComponent::BroadcastPresentationIfChanged()
{
	const FGKitInteractionPresentationData NewData = GetPresentationData();
	const bool bChanged = !bHasLastPresentationData
		|| LastPresentationData.bShowDisplayName != NewData.bShowDisplayName
		|| !LastPresentationData.DisplayName.EqualTo(NewData.DisplayName)
		|| LastPresentationData.bShowPrimary != NewData.bShowPrimary
		|| !LastPresentationData.PrimaryLabel.EqualTo(NewData.PrimaryLabel)
		|| LastPresentationData.bShowSecondary != NewData.bShowSecondary
		|| !LastPresentationData.SecondaryLabel.EqualTo(NewData.SecondaryLabel);
	if (bChanged)
	{
		LastPresentationData = NewData;
		bHasLastPresentationData = true;
		OnPresentationDataChanged.Broadcast(NewData);
	}
}

void UGKitInteractorComponent::RefreshNow()
{
	if (bIsRefreshing)
	{
		return;
	}
	TGuardValue<bool> RefreshGuard(bIsRefreshing, true);
	SyncRuntimeSources();

	if (!IsInteractionEnabled())
	{
		ClearInteractionState();
		return;
	}
	if (bAwaitingPossessionAfterUnpossess)
	{
		ClearInteractionState();
		return;
	}

	UpdateTraceTargetingCandidate();
	AActor* Candidate = TargetingCandidate.Get();
	const bool bCandidateOrdinary = HasAvailableDirectAction(
		Candidate,
		ActiveContext.Trace.bEnabled
			&& TraceCandidate.Get() == Candidate
			&& !ActiveContext.Trace.bHandleOutOfProximityAsRemote);
	const bool bCandidateFocus = HasFocusFeature(Candidate);
	const bool bCandidateRemote = HasAvailableRemoteAction(Candidate);
	const bool bCandidateClaimsPriority = bCandidateOrdinary || bCandidateFocus || bCandidateRemote;

	AActor* Resolved = nullptr;
	if (bCandidateOrdinary)
	{
		Resolved = Candidate;
	}
	else if (!bCandidateClaimsPriority)
	{
		Resolved = ResolveProximityActor();
	}
	UpdateHintCandidates();

	const AActor* FocusTarget = bCandidateFocus ? Candidate : (HasFocusFeature(Resolved) ? Resolved : nullptr);
	SetFocusedTarget(const_cast<AActor*>(FocusTarget));
	SetCurrentTarget(Resolved);
	UpdateHintPresentation();
}

bool UGKitInteractorComponent::GetCurrentAction(const EGKitInteractionSlot Slot, FGKitInteractionAction& OutAction) const
{
	return IsInteractionEnabled() && FindAction(CurrentActions, Slot, OutAction);
}

FGKitInteractionPresentationData UGKitInteractorComponent::GetPresentationData() const
{
	FGKitInteractionPresentationData Data;
	Data.DisplayName = LastFocusName;
	Data.bShowDisplayName = FocusedTarget.IsValid() && !Data.DisplayName.IsEmpty();
	Data.PrimaryLabel = LastPrimaryLabel;
	Data.bShowPrimary = !Data.PrimaryLabel.IsEmpty();
	Data.SecondaryLabel = LastSecondaryLabel;
	Data.bShowSecondary = !Data.SecondaryLabel.IsEmpty();
	return Data;
}

bool UGKitInteractorComponent::ExecuteOrdinarySlotOnTarget(AActor* Target, const EGKitInteractionSlot Slot, const bool bIgnoreRange)
{
	if (!IsInteractionEnabled() || !IsInDirectReach(Target, bIgnoreRange))
	{
		return false;
	}

	UObject* Provider = ResolveInteractableProvider(Target);
	if (!Provider)
	{
		return false;
	}

	TArray<FGKitInteractionAction> Actions;
	IGKitInteractable::Execute_GetInteractionActions(Provider, GetOwner(), Actions);
	FGKitInteractionAction Action;
	if (!FindAction(Actions, Slot, Action) || !Action.bAvailable)
	{
		return false;
	}

	const float Distance = FVector::Dist(GetInteractionOriginLocation(), GetTargetInteractionLocation(Target));
	if (!bIgnoreRange && Distance > Action.RequiredRange)
	{
		return false;
	}

	const bool bSucceeded = IGKitInteractable::Execute_ExecuteInteraction(Provider, GetOwner(), Slot);
	OnInteractionExecuted.Broadcast(Target, Slot, Action.ActionTag, bSucceeded);
	RefreshNow();
	return bSucceeded;
}

bool UGKitInteractorComponent::ExecuteRemoteSlotOnTarget(AActor* Target, const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled())
	{
		return false;
	}

	FGKitInteractionAction Action;
	if (!IsRemoteSlotAvailable(Target, Slot, &Action))
	{
		return false;
	}

	UObject* Provider = ResolveInteractableProvider(Target);
	if (!Provider || !Provider->GetClass()->ImplementsInterface(UGKitInteractableContext::StaticClass()))
	{
		return false;
	}

	const bool bSucceeded = IGKitInteractableContext::Execute_ExecuteRemoteInteraction(Provider, GetOwner(), Slot);
	OnInteractionExecuted.Broadcast(Target, Slot, Action.ActionTag, bSucceeded);
	RefreshNow();
	return bSucceeded;
}

bool UGKitInteractorComponent::ExecuteSlot(const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled())
	{
		return false;
	}

	AActor* Target = CurrentTarget.Get();
	if (!Target || !HasAvailableDirectAction(Target))
	{
		RefreshNow();
		Target = CurrentTarget.Get();
	}
	return ExecuteTargetSlot(Target, Slot, TraceCandidate.Get() == Target && ActiveContext.Trace.bEnabled);
}

bool UGKitInteractorComponent::ExecuteRemoteSlot(const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled())
	{
		return false;
	}

	AActor* Target = TargetingCandidate.Get();
	if (!IsRemoteSlotAvailable(Target, Slot))
	{
		RefreshNow();
		Target = TargetingCandidate.Get();
	}
	return ExecuteRemoteSlotOnTarget(Target, Slot);
}

bool UGKitInteractorComponent::ExecuteTargetSlot(AActor* Target, const EGKitInteractionSlot Slot, const bool bTraceSource)
{
	if (bTraceSource && !ActiveContext.Trace.bHandleOutOfProximityAsRemote)
	{
		return ExecuteOrdinarySlotOnTarget(Target, Slot, true);
	}
	if (IsInDirectReach(Target))
	{
		// Reach selects the lane. An unavailable Direct slot never falls through to Remote.
		return ExecuteOrdinarySlotOnTarget(Target, Slot);
	}
	return (!bTraceSource || ActiveContext.Trace.bHandleOutOfProximityAsRemote)
		? ExecuteRemoteSlotOnTarget(Target, Slot)
		: false;
}

bool UGKitInteractorComponent::ExecuteCursorSlot(const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled() || !ActiveContext.Trace.bEnabled
		|| ActiveContext.Trace.Source != EGKitInteractionTraceSource::Cursor || !PointerController.IsValid())
	{
		return false;
	}

	AActor* PointerTarget = ResolveCursorActor();
	if (!PointerTarget)
	{
		RefreshNow();
		return false;
	}

	// This lane stays bound to the sampled pointer Actor; no proximity/current-target fallback occurs.
	return ExecuteTargetSlot(PointerTarget, Slot, true);
}

bool UGKitInteractorComponent::ExecutePrimary()
{
	if (!IsInteractionEnabled())
	{
		return false;
	}
	if (!CurrentTarget.IsValid() || !HasAvailableDirectAction(CurrentTarget.Get()))
	{
		RefreshNow();
	}
	return CurrentTarget.IsValid()
		? ExecuteSlot(EGKitInteractionSlot::Primary)
		: ExecuteTargetSlot(TargetingCandidate.Get(), EGKitInteractionSlot::Primary,
			TraceCandidate.Get() == TargetingCandidate.Get() && ActiveContext.Trace.bEnabled);
}

bool UGKitInteractorComponent::ExecuteSecondary()
{
	if (!IsInteractionEnabled())
	{
		return false;
	}
	if (!CurrentTarget.IsValid() || !HasAvailableDirectAction(CurrentTarget.Get()))
	{
		RefreshNow();
	}
	return CurrentTarget.IsValid()
		? ExecuteSlot(EGKitInteractionSlot::Secondary)
		: ExecuteTargetSlot(TargetingCandidate.Get(), EGKitInteractionSlot::Secondary,
			TraceCandidate.Get() == TargetingCandidate.Get() && ActiveContext.Trace.bEnabled);
}

bool UGKitInteractorComponent::ExecuteCursorPrimary()
{
	return ExecuteCursorSlot(EGKitInteractionSlot::Primary);
}

bool UGKitInteractorComponent::ExecuteCursorSecondary()
{
	return ExecuteCursorSlot(EGKitInteractionSlot::Secondary);
}

bool UGKitInteractorComponent::ExecuteRemote()
{
	return ExecuteRemoteSlot(EGKitInteractionSlot::Primary);
}

int32 UGKitInteractorComponent::GetInputLaneIndex(const EGKitInteractionSlot Slot, const EGKitInteractionInputSource Source) const
{
	return (Source == EGKitInteractionInputSource::Cursor ? 2 : 0)
		+ (Slot == EGKitInteractionSlot::Secondary ? 1 : 0);
}

bool UGKitInteractorComponent::PressInputLane(const EGKitInteractionSlot Slot, const EGKitInteractionInputSource Source)
{
	if (!IsInteractionEnabled())
	{
		return false;
	}

	if (Source == EGKitInteractionInputSource::Direct)
	{
		RefreshNow();
	}
	AActor* InputTarget = Source == EGKitInteractionInputSource::Cursor
		? ResolveCursorActor()
		: (CurrentTarget.IsValid() ? CurrentTarget.Get() : TargetingCandidate.Get());
	if (!IsValid(InputTarget))
	{
		return false;
	}

	const int32 LaneIndex = GetInputLaneIndex(Slot, Source);
	const uint8 LaneBit = static_cast<uint8>(1u << LaneIndex);
	if ((ActiveInputMask & LaneBit) != 0)
	{
		return false;
	}
	ActiveInputMask |= LaneBit;
	ActiveInputTargets[LaneIndex] = InputTarget;

	const bool bSucceeded = ExecuteTargetSlot(
		InputTarget,
		Slot,
		Source == EGKitInteractionInputSource::Cursor
			|| (TraceCandidate.Get() == InputTarget && ActiveContext.Trace.bEnabled));

	if (!bSucceeded)
	{
		if ((ActiveInputMask & LaneBit) != 0)
		{
			ActiveInputMask &= static_cast<uint8>(~LaneBit);
			ActiveInputTargets[LaneIndex].Reset();
		}
		return false;
	}
	return (ActiveInputMask & LaneBit) != 0 && IsInteractionEnabled();
}

void UGKitInteractorComponent::EndInputLane(const EGKitInteractionSlot Slot, const EGKitInteractionInputSource Source, const bool bCancelled)
{
	const int32 LaneIndex = GetInputLaneIndex(Slot, Source);
	const uint8 LaneBit = static_cast<uint8>(1u << LaneIndex);
	if ((ActiveInputMask & LaneBit) == 0)
	{
		return;
	}

	AActor* Target = ActiveInputTargets[LaneIndex].Get();
	ActiveInputMask &= static_cast<uint8>(~LaneBit);
	ActiveInputTargets[LaneIndex].Reset();
	OnInteractionInputReleased.Broadcast(Target, Slot, Source, bCancelled);
}

void UGKitInteractorComponent::CancelActiveInputs()
{
	for (int32 LaneIndex = 0; LaneIndex < 4; ++LaneIndex)
	{
		if ((ActiveInputMask & static_cast<uint8>(1u << LaneIndex)) == 0)
		{
			continue;
		}
		const EGKitInteractionInputSource Source = LaneIndex >= 2
			? EGKitInteractionInputSource::Cursor
			: EGKitInteractionInputSource::Direct;
		const EGKitInteractionSlot Slot = (LaneIndex % 2) == 1
			? EGKitInteractionSlot::Secondary
			: EGKitInteractionSlot::Primary;
		EndInputLane(Slot, Source, true);
	}
}

bool UGKitInteractorComponent::PressPrimary() { return PressInputLane(EGKitInteractionSlot::Primary, EGKitInteractionInputSource::Direct); }
void UGKitInteractorComponent::ReleasePrimary() { EndInputLane(EGKitInteractionSlot::Primary, EGKitInteractionInputSource::Direct, false); }
bool UGKitInteractorComponent::PressSecondary() { return PressInputLane(EGKitInteractionSlot::Secondary, EGKitInteractionInputSource::Direct); }
void UGKitInteractorComponent::ReleaseSecondary() { EndInputLane(EGKitInteractionSlot::Secondary, EGKitInteractionInputSource::Direct, false); }
bool UGKitInteractorComponent::PressCursorPrimary() { return PressInputLane(EGKitInteractionSlot::Primary, EGKitInteractionInputSource::Cursor); }
void UGKitInteractorComponent::ReleaseCursorPrimary() { EndInputLane(EGKitInteractionSlot::Primary, EGKitInteractionInputSource::Cursor, false); }
bool UGKitInteractorComponent::PressCursorSecondary() { return PressInputLane(EGKitInteractionSlot::Secondary, EGKitInteractionInputSource::Cursor); }
void UGKitInteractorComponent::ReleaseCursorSecondary() { EndInputLane(EGKitInteractionSlot::Secondary, EGKitInteractionInputSource::Cursor, false); }
