#include "Gameplay/Interaction/GKitInteractorComponent.h"

#include "Components/SceneComponent.h"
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

UGKitInteractorComponent::UGKitInteractorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitInteractorComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshNow();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RefreshTimer,
			this,
			&ThisClass::RefreshNow,
			FMath::Max(0.01f, RefreshInterval),
			true,
			FMath::Max(0.01f, RefreshInterval));
	}
}

void UGKitInteractorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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
	CancelActiveInputs();
	ClearInteractionState();
	Super::EndPlay(EndPlayReason);
}

bool UGKitInteractorComponent::IsInteractionEnabled() const
{
	return bInteractionEnabled && bWorldInteractionAvailable;
}

FVector UGKitInteractorComponent::GetInteractionOriginLocation() const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}

	if (UActorComponent* OriginComponent = InteractionOrigin.GetComponent(Owner))
	{
		if (const USceneComponent* SceneComponent = Cast<USceneComponent>(OriginComponent))
		{
			return SceneComponent->GetComponentLocation();
		}
	}
	return Owner->GetActorLocation();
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
		PointerController = DesiredController;
		TargetingCandidate.Reset();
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

void UGKitInteractorComponent::SyncInputBindings()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	UEnhancedInputComponent* DesiredInput = Pawn ? Cast<UEnhancedInputComponent>(Pawn->InputComponent) : nullptr;
	UGKitInputProfile* DesiredProfile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	if (!bBindProfileInteractionActions || !DesiredInput || !DesiredProfile)
	{
		RemoveInputBindings();
		return;
	}
	if (BoundInputComponent.Get() == DesiredInput && BoundInputProfile.Get() == DesiredProfile)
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
}

void UGKitInteractorComponent::HandlePrimaryStarted() { PressPrimary(); }
void UGKitInteractorComponent::HandlePrimaryEnded() { ReleasePrimary(); }
void UGKitInteractorComponent::HandleSecondaryStarted() { PressSecondary(); }
void UGKitInteractorComponent::HandleSecondaryEnded() { ReleaseSecondary(); }
void UGKitInteractorComponent::HandleCursorPrimaryStarted() { PressCursorPrimary(); }
void UGKitInteractorComponent::HandleCursorPrimaryEnded() { ReleaseCursorPrimary(); }
void UGKitInteractorComponent::HandleCursorSecondaryStarted() { PressCursorSecondary(); }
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
	PointerController = Controller;
	TargetingCandidate.Reset();
	SyncRuntimeSources();
	RefreshNow();
}

void UGKitInteractorComponent::SetPointerTargetingEnabled(const bool bEnabled)
{
	if (bPointerTargetingEnabled == bEnabled)
	{
		return;
	}

	bPointerTargetingEnabled = bEnabled;
	if (!bPointerTargetingEnabled)
	{
		TargetingCandidate.Reset();
	}
	RefreshNow();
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
		TargetingCandidate.Reset();
		return;
	}
	TargetingCandidate = Candidate;
}

void UGKitInteractorComponent::ClearTargetingCandidate()
{
	TargetingCandidate.Reset();
}

void UGKitInteractorComponent::UpdatePointerTargetingCandidate()
{
	// External candidates remain untouched unless a cursor source is configured.
	if (bPointerTargetingEnabled && PointerController.IsValid())
	{
		SetTargetingCandidate(ResolvePointerActor());
	}
}

AActor* UGKitInteractorComponent::ResolvePointerActor() const
{
	const APlayerController* PC = PointerController.Get();
	if (!bPointerTargetingEnabled || !PC)
	{
		return nullptr;
	}

	FHitResult Hit;
	if (!PC->GetHitResultUnderCursor(TraceChannel, false, Hit))
	{
		return nullptr;
	}

	AActor* HitActor = Hit.GetActor();
	if (!IsValid(HitActor))
	{
		return nullptr;
	}

	return FVector::Dist(GetInteractionOriginLocation(), HitActor->GetActorLocation()) <= PointerTraceDistance
		? HitActor
		: nullptr;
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

void UGKitInteractorComponent::ClearInteractionState()
{
	TargetingCandidate.Reset();
	SetFocusedTarget(nullptr);
	SetCurrentTarget(nullptr);
	BroadcastPresentationIfChanged();
}

AActor* UGKitInteractorComponent::ResolveProximityActor() const
{
	if (!bProximityEnabled || ProximityRadius <= 0.0f)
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
		FCollisionShape::MakeSphere(ProximityRadius),
		Params))
	{
		return nullptr;
	}

	AActor* Best = nullptr;
	float BestDistanceSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!ResolveInteractableProvider(Candidate) || !IsCandidateUsable(Candidate))
		{
			continue;
		}

		const float DistanceSq = FVector::DistSquared(Origin, Candidate->GetActorLocation());
		if (DistanceSq < BestDistanceSq)
		{
			Best = Candidate;
			BestDistanceSq = DistanceSq;
		}
	}
	return Best;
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

bool UGKitInteractorComponent::IsCandidateUsable(AActor* Candidate) const
{
	UObject* Provider = ResolveInteractableProvider(Candidate);
	if (!Provider)
	{
		return false;
	}

	FGKitInteractionProfile Profile;
	GetProfile(Candidate, Profile);
	if (Profile.Proximity == 0.0f)
	{
		return false;
	}

	const float Distance = FVector::Dist(GetInteractionOriginLocation(), Candidate->GetActorLocation());
	if (Profile.Proximity > 0.0f && Distance > Profile.Proximity)
	{
		return false;
	}

	TArray<FGKitInteractionAction> Actions;
	IGKitInteractable::Execute_GetInteractionActions(Provider, GetOwner(), Actions);
	for (const FGKitInteractionAction& Action : Actions)
	{
		if (Action.bAvailable && Distance <= Action.RequiredRange)
		{
			return true;
		}
	}
	return false;
}

bool UGKitInteractorComponent::HasFocusFeature(AActor* Candidate) const
{
	FGKitInteractionProfile Profile;
	return GetProfile(Candidate, Profile) && Profile.bFocus;
}

bool UGKitInteractorComponent::GetRemoteActions(AActor* Candidate, TArray<FGKitInteractionAction>& OutActions) const
{
	OutActions.Reset();
	if (!IsValid(Candidate) || IsCandidateUsable(Candidate))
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

	UpdatePointerTargetingCandidate();
	AActor* Candidate = TargetingCandidate.Get();
	const bool bCandidateOrdinary = IsCandidateUsable(Candidate);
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

	const AActor* FocusTarget = bCandidateFocus ? Candidate : (HasFocusFeature(Resolved) ? Resolved : nullptr);
	SetFocusedTarget(const_cast<AActor*>(FocusTarget));
	SetCurrentTarget(Resolved);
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

bool UGKitInteractorComponent::ExecuteOrdinarySlotOnTarget(AActor* Target, const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled() || !IsCandidateUsable(Target))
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

	const float Distance = FVector::Dist(GetInteractionOriginLocation(), Target->GetActorLocation());
	if (Distance > Action.RequiredRange)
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
	if (!Target || !IsCandidateUsable(Target))
	{
		RefreshNow();
		Target = CurrentTarget.Get();
	}
	return ExecuteOrdinarySlotOnTarget(Target, Slot);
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

bool UGKitInteractorComponent::ExecuteCursorSlot(const EGKitInteractionSlot Slot)
{
	if (!IsInteractionEnabled() || !bPointerTargetingEnabled || !PointerController.IsValid())
	{
		return false;
	}

	AActor* PointerTarget = ResolvePointerActor();
	if (!PointerTarget)
	{
		RefreshNow();
		return false;
	}

	// This lane stays bound to the sampled pointer Actor; no proximity/current-target fallback occurs.
	return IsCandidateUsable(PointerTarget)
		? ExecuteOrdinarySlotOnTarget(PointerTarget, Slot)
		: ExecuteRemoteSlotOnTarget(PointerTarget, Slot);
}

bool UGKitInteractorComponent::ExecutePrimary()
{
	if (!IsInteractionEnabled())
	{
		return false;
	}
	if (!CurrentTarget.IsValid() || !IsCandidateUsable(CurrentTarget.Get()))
	{
		RefreshNow();
	}
	return CurrentTarget.IsValid()
		? ExecuteSlot(EGKitInteractionSlot::Primary)
		: ExecuteRemoteSlot(EGKitInteractionSlot::Primary);
}

bool UGKitInteractorComponent::ExecuteSecondary()
{
	if (!IsInteractionEnabled())
	{
		return false;
	}
	if (!CurrentTarget.IsValid() || !IsCandidateUsable(CurrentTarget.Get()))
	{
		RefreshNow();
	}
	return CurrentTarget.IsValid()
		? ExecuteSlot(EGKitInteractionSlot::Secondary)
		: ExecuteRemoteSlot(EGKitInteractionSlot::Secondary);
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
		? ResolvePointerActor()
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

	const bool bSucceeded = Source == EGKitInteractionInputSource::Cursor
		? (IsCandidateUsable(InputTarget)
			? ExecuteOrdinarySlotOnTarget(InputTarget, Slot)
			: ExecuteRemoteSlotOnTarget(InputTarget, Slot))
		: (CurrentTarget.Get() == InputTarget
			? ExecuteOrdinarySlotOnTarget(InputTarget, Slot)
			: ExecuteRemoteSlotOnTarget(InputTarget, Slot));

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
