#include "Input/GKitInputRouterComponent.h"

#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "Application/Configuration/GKitProjectSettings.h"
#include "Input/GKitInputProfile.h"
#include "Input/GKitInputUserSettings.h"
#include "Input/GKitInputReceiver.h"
#include "Camera/GKitCameraLookReceiver.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/GKitCameraDirector.h"
#include "CommonInputSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/InputSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Presentation/UI/GKitUIRootHostComponent.h"
#include "Presentation/UI/GKitUIRootWidget.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitInputRouter, Log, All);

UGKitInputRouterComponent::UGKitInputRouterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
	DefaultLookReceiver.Kind = EGKitInputReceiverKind::Controller;
}

void UGKitInputRouterComponent::BeginPlay()
{
	Super::BeginPlay();

	if (APlayerController* PlayerController = GetLocalPlayerController())
	{
		bPreviousShowMouseCursor = PlayerController->bShowMouseCursor;
		bPreviousEnableClickEvents = PlayerController->bEnableClickEvents;
		bPreviousEnableMouseOverEvents = PlayerController->bEnableMouseOverEvents;
		bCapturedControllerInputState = true;
		PlayerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}

	BindApplicationSubsystem();
	BindLocalPlayerSubsystems();
	RefreshInputRouting();
}

void UGKitInputRouterComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	ULocalPlayer* CurrentLocalPlayer = PlayerController && PlayerController->IsLocalController()
		? PlayerController->GetLocalPlayer()
		: nullptr;
	UInputComponent* CurrentInputComponent = PlayerController ? PlayerController->InputComponent : nullptr;
	if (CurrentLocalPlayer != CachedLocalPlayer.Get()
		|| CurrentInputComponent != CachedInputComponent.Get())
	{
		RefreshInputRouting();
	}
}

void UGKitInputRouterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bHasPublishedAvailability)
	{
		SetAvailability(false, false);
	}

	if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
	{
		Application->OnApplicationPhaseChanged.RemoveDynamic(this, &ThisClass::HandleApplicationPhaseChanged);
	}
	if (UGKitUIFlowSubsystem* UIFlow = UIFlowSubsystem.Get())
	{
		UIFlow->OnEffectivePolicyChanged.RemoveDynamic(this, &ThisClass::HandleEffectivePolicyChanged);
	}
	if (APlayerController* PlayerController = GetLocalPlayerController())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}

	RemoveManagedMappingContexts();
	RemoveLoadingConfirmBinding();
	RemoveGameplayBackBinding();
	RemoveCameraActionBindings();
	for (const TWeakObjectPtr<AActor>& OwnerActor : InputRouteOwnerActors)
		if (AActor* Actor = OwnerActor.Get()) Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleInputRouteOwnerEndPlay);
	InputRouteOwnerActors.Reset();
	InputRouteOverrides.Reset();
	InputPolicyOwners.Reset();
	CinematicInputOwners.Reset();
	UpdateOwnedMoveInputBlock(nullptr, false);
	RestoreControllerInputState();
	ApplicationSubsystem.Reset();
	UIFlowSubsystem.Reset();
	CachedInputSubsystem.Reset();
	CachedLocalPlayer.Reset();
	CachedInputComponent.Reset();

	Super::EndPlay(EndPlayReason);
}

APlayerController* UGKitInputRouterComponent::GetLocalPlayerController() const
{
	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	return PlayerController && PlayerController->IsLocalController() ? PlayerController : nullptr;
}

void UGKitInputRouterComponent::BindApplicationSubsystem()
{
	UGKitApplicationSubsystem* CurrentApplication = nullptr;
	if (APlayerController* PlayerController = GetLocalPlayerController())
	{
		if (UGameInstance* GameInstance = PlayerController->GetGameInstance())
		{
			CurrentApplication = GameInstance->GetSubsystem<UGKitApplicationSubsystem>();
		}
	}

	UGKitApplicationSubsystem* PreviousApplication = ApplicationSubsystem.Get();
	if (PreviousApplication == CurrentApplication)
	{
		return;
	}

	if (PreviousApplication)
	{
		PreviousApplication->OnApplicationPhaseChanged.RemoveDynamic(this, &ThisClass::HandleApplicationPhaseChanged);
	}
	ApplicationSubsystem = CurrentApplication;
	if (CurrentApplication)
	{
		CurrentApplication->OnApplicationPhaseChanged.AddUniqueDynamic(this, &ThisClass::HandleApplicationPhaseChanged);
	}
}

void UGKitInputRouterComponent::BindLocalPlayerSubsystems()
{
	APlayerController* PlayerController = GetLocalPlayerController();
	CachedInputComponent = PlayerController ? PlayerController->InputComponent : nullptr;
	ULocalPlayer* CurrentLocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	ULocalPlayer* PreviousLocalPlayer = CachedLocalPlayer.Get();
	UEnhancedInputLocalPlayerSubsystem* CurrentInputSubsystem = CurrentLocalPlayer
		? CurrentLocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	UGKitUIFlowSubsystem* CurrentUIFlow = CurrentLocalPlayer
		? CurrentLocalPlayer->GetSubsystem<UGKitUIFlowSubsystem>()
		: nullptr;

	if (PreviousLocalPlayer != CurrentLocalPlayer || CachedInputSubsystem.Get() != CurrentInputSubsystem)
	{
		RemoveManagedMappingContexts();
		CachedLocalPlayer = CurrentLocalPlayer;
		CachedInputSubsystem = CurrentInputSubsystem;
	}

	UGKitUIFlowSubsystem* PreviousUIFlow = UIFlowSubsystem.Get();
	if (PreviousUIFlow != CurrentUIFlow)
	{
		if (PreviousUIFlow)
		{
			PreviousUIFlow->OnEffectivePolicyChanged.RemoveDynamic(this, &ThisClass::HandleEffectivePolicyChanged);
		}
		UIFlowSubsystem = CurrentUIFlow;
		if (CurrentUIFlow)
		{
			CurrentUIFlow->OnEffectivePolicyChanged.AddUniqueDynamic(this, &ThisClass::HandleEffectivePolicyChanged);
		}
	}
}

UGKitInputProfile* UGKitInputRouterComponent::ResolveInputProfile()
{
	UGKitApplicationConfig* Config = nullptr;
	if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
	{
		Config = Application->GetApplicationConfig();
	}
	if (!IsValid(Config))
	{
		Config = UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig();
	}

	const auto LoadProfile = [this](const TSoftObjectPtr<UGKitInputProfile>& ProfileReference, const TCHAR* Source) -> UGKitInputProfile*
	{
		if (ProfileReference.IsNull())
		{
			return nullptr;
		}

		const FSoftObjectPath ProfilePath = ProfileReference.ToSoftObjectPath();
		if (ResolvedProfilePath != ProfilePath)
		{
			ReportedConfigurationWarnings.Reset();
			ResolvedProfilePath = ProfilePath;
			ActiveInputProfile = ProfileReference.LoadSynchronous();
			if (!IsValid(ActiveInputProfile))
			{
				UE_LOG(LogGKitInputRouter, Error, TEXT("Failed to load %s Input Profile '%s'."), Source, *ProfilePath.ToString());
			}
		}
		return ActiveInputProfile;
	};

	if (Config)
	{
		if (UGKitInputProfile* ConfigProfile = LoadProfile(Config->DefaultInputProfile, TEXT("Application Config")))
		{
			return ConfigProfile;
		}
	}

	const UGKitProjectSettings* Settings = GetDefault<UGKitProjectSettings>();
	if (Settings)
	{
		if (UGKitInputProfile* FallbackProfile = LoadProfile(Settings->DefaultInputProfile, TEXT("GKit default")))
		{
			return FallbackProfile;
		}
	}

	ActiveInputProfile = nullptr;
	ResolvedProfilePath.Reset();
	ReportedConfigurationWarnings.Reset();
	UE_LOG(LogGKitInputRouter, Error, TEXT("No usable Input Profile is assigned to the Application Config or GKit Project Settings fallback."));
	return nullptr;
}

void UGKitInputRouterComponent::RefreshInputRouting()
{
	BindApplicationSubsystem();
	BindLocalPlayerSubsystems();

	APlayerController* PlayerController = GetLocalPlayerController();
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = CachedInputSubsystem.Get();
	if (!PlayerController || !PlayerController->GetLocalPlayer() || !InputSubsystem)
	{
		RemoveManagedMappingContexts();
		RemoveLoadingConfirmBinding();
		RemoveGameplayBackBinding();
		RemoveCameraActionBindings();
		SetAvailability(false, false);
		bCameraInputAvailable = false;
		return;
	}

	const EGKitApplicationPhase Phase = ApplicationSubsystem.IsValid()
		? ApplicationSubsystem->GetApplicationPhase()
		: EGKitApplicationPhase::Boot;
	const bool bHasFlowStacks = UIFlowSubsystem.IsValid() && UIFlowSubsystem->HasRegisteredStacks();
	const bool bHasActiveFlowEntry = bHasFlowStacks && UIFlowSubsystem->HasActiveFlowEntry();

	FGKitUIFlowPolicy Policy;
	Policy.InputMode = EGKitUIFlowInputMode::GameAndUI;
	Policy.bBlocksWorldInteraction = false;
	if (UIFlowSubsystem.IsValid())
	{
		Policy = UIFlowSubsystem->GetEffectivePolicy();
	}

	ResolveInputProfile();
	RefreshCameraActionBindings(bInspectInputEnabled && Phase == EGKitApplicationPhase::Gameplay);
	RefreshLoadingConfirmBinding(Phase);
	RefreshGameplayBackBinding(Phase);
	ReconcileMappingContexts(Phase, Policy, bHasActiveFlowEntry);
	ApplyCursorVisibility(Phase, Policy, bHasActiveFlowEntry);
}

void UGKitInputRouterComponent::RefreshCameraActionBindings(const bool bInspectRoute)
{
	APlayerController* PlayerController = GetLocalPlayerController();
	UEnhancedInputComponent* EnhancedInput = PlayerController
		? Cast<UEnhancedInputComponent>(PlayerController->InputComponent)
		: nullptr;
	UInputAction* DesiredLook = nullptr;
	UInputAction* DesiredZoom = nullptr;
	if (ActiveInputProfile)
	{
		if (bInspectRoute)
		{
			DesiredLook = ActiveInputProfile->InspectRotateAction.LoadSynchronous();
			if (!DesiredLook)
			{
				const TCHAR* Message = ActiveInputProfile->InspectRotateAction.IsNull()
					? TEXT("Input Profile has no Inspect Rotate Action; the Router keeps its regular Look Action bound. Map that action in the existing Inspect Mapping Context if Inspect must rotate the camera.")
					: TEXT("Input Profile Inspect Rotate Action could not be loaded; the Router falls back to its regular Look Action.");
				WarnConfigurationOnce(TEXT("inspect-look-action"), Message);
				DesiredLook = ActiveInputProfile->LookAction.LoadSynchronous();
			}
			DesiredZoom = ActiveInputProfile->InspectZoomAction.LoadSynchronous();
			if (!DesiredZoom)
			{
				const TCHAR* Message = ActiveInputProfile->InspectZoomAction.IsNull()
					? TEXT("Input Profile has no Inspect Zoom Action; the Router keeps its regular Camera Zoom Action bound. Map that action in the existing Inspect Mapping Context if Inspect must zoom the camera.")
					: TEXT("Input Profile Inspect Zoom Action could not be loaded; the Router falls back to its regular Camera Zoom Action.");
				WarnConfigurationOnce(TEXT("inspect-zoom-action"), Message);
				DesiredZoom = ActiveInputProfile->CameraZoomAction.LoadSynchronous();
			}
		}
		else
		{
			DesiredLook = ActiveInputProfile->LookAction.LoadSynchronous();
			DesiredZoom = ActiveInputProfile->CameraZoomAction.LoadSynchronous();
		}
	}
	UInputAction* DesiredSkip = ActiveInputProfile ? ActiveInputProfile->CinematicSkipAction.LoadSynchronous() : nullptr;
	if (CameraInputComponent.Get() == EnhancedInput
		&& CameraLookAction.Get() == DesiredLook
		&& CameraZoomAction.Get() == DesiredZoom
		&& CameraSkipAction.Get() == DesiredSkip)
	{
		return;
	}
	RemoveCameraActionBindings();
	if (!EnhancedInput) return;
	CameraInputComponent = EnhancedInput;
	CameraLookAction = DesiredLook;
	CameraZoomAction = DesiredZoom;
	CameraSkipAction = DesiredSkip;
	if (DesiredLook)
	{
		CameraLookBindingHandle = EnhancedInput->BindAction(DesiredLook, ETriggerEvent::Triggered,
			this, &ThisClass::HandleCameraLookAction).GetHandle();
		bHasCameraLookBinding = true;
	}
	if (DesiredZoom)
	{
		CameraZoomBindingHandle = EnhancedInput->BindAction(DesiredZoom, ETriggerEvent::Triggered,
			this, &ThisClass::HandleCameraZoomAction).GetHandle();
		bHasCameraZoomBinding = true;
	}
	if (DesiredSkip)
	{
		CameraSkipBindingHandle = EnhancedInput->BindAction(DesiredSkip, ETriggerEvent::Started,
			this, &ThisClass::HandleCinematicSkipAction).GetHandle();
		bHasCameraSkipBinding = true;
	}
}

void UGKitInputRouterComponent::RemoveCameraActionBindings()
{
	if (UEnhancedInputComponent* Input = CameraInputComponent.Get())
	{
		if (bHasCameraLookBinding) Input->RemoveBindingByHandle(CameraLookBindingHandle);
		if (bHasCameraZoomBinding) Input->RemoveBindingByHandle(CameraZoomBindingHandle);
		if (bHasCameraSkipBinding) Input->RemoveBindingByHandle(CameraSkipBindingHandle);
	}
	CameraInputComponent.Reset();
	CameraLookAction.Reset();
	CameraZoomAction.Reset();
	CameraSkipAction.Reset();
	CameraLookBindingHandle = 0;
	CameraZoomBindingHandle = 0;
	CameraSkipBindingHandle = 0;
	bHasCameraLookBinding = false;
	bHasCameraZoomBinding = false;
	bHasCameraSkipBinding = false;
}

void UGKitInputRouterComponent::HandleCameraLookAction(const FInputActionValue& Value)
{
	if (!bCameraInputAvailable || Value.GetValueType() != EInputActionValueType::Axis2D || !ActiveInputProfile) return;
	APlayerController* PlayerController = GetLocalPlayerController();
	if (!IsValid(PlayerController)) return;
	bool bMouse = true;
	UEnhancedInputLocalPlayerSubsystem* EnhancedInput = CachedInputSubsystem.Get();
	if (ULocalPlayer* Player = PlayerController->GetLocalPlayer())
	{
		if (const UCommonInputSubsystem* CommonInput = Player->GetSubsystem<UCommonInputSubsystem>())
			bMouse = CommonInput->GetCurrentInputType() == ECommonInputType::MouseAndKeyboard;
	}
	const UGKitInputUserSettings* Settings = EnhancedInput
		? Cast<UGKitInputUserSettings>(EnhancedInput->GetUserSettings()) : nullptr;
	const float Sensitivity = Settings && Settings->bHasLookSensitivityOverride
		? (bMouse ? Settings->MouseLookSensitivity : Settings->GamepadLookSensitivity)
		: (bMouse ? ActiveInputProfile->MouseLookSensitivity : ActiveInputProfile->GamepadLookSensitivity);
	FVector2D Delta = Value.Get<FVector2D>() * Sensitivity;
	if (bMouse)
	{
		const bool bInvertX = Settings && Settings->bHasLookInversionOverride
			? Settings->bInvertMouseLookX : ActiveInputProfile->bInvertMouseLookX;
		const bool bInvertY = Settings && Settings->bHasLookInversionOverride
			? Settings->bInvertMouseLookY : ActiveInputProfile->bInvertMouseLookY;
		if (bInvertX) Delta.X *= -1.0f;
		Delta.Y *= bInvertY ? 1.0f : -1.0f;
	}
	else
	{
		const bool bInvertX = Settings && Settings->bHasLookInversionOverride
			? Settings->bInvertGamepadLookX : ActiveInputProfile->bInvertGamepadLookX;
		const bool bInvertY = Settings && Settings->bHasLookInversionOverride
			? Settings->bInvertGamepadLookY : ActiveInputProfile->bInvertGamepadLookY;
		Delta *= GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
		if (bInvertX) Delta.X *= -1.0f;
		if (bInvertY) Delta.Y *= -1.0f;
	}
	DispatchLook(Delta);
}

void UGKitInputRouterComponent::HandleCameraZoomAction(const FInputActionValue& Value)
{
	if (bCameraInputAvailable && Value.GetValueType() == EInputActionValueType::Axis1D)
	{
		const float Axis = Value.Get<float>();
		DispatchZoom(Axis);
	}
}

void UGKitInputRouterComponent::HandleCinematicSkipAction(const FInputActionValue&)
{
	if (!CinematicInputOwners.IsEmpty())
	{
		OnCinematicSkipInputRequested.Broadcast();
	}
}

bool UGKitInputRouterComponent::MakeRuntimeRouteTarget(
	const FGKitInputReceiverTarget& Source, FRuntimeInputRouteTarget& OutTarget)
{
	OutTarget = FRuntimeInputRouteTarget();
	OutTarget.Kind = Source.Kind;
	if (Source.Kind == EGKitInputReceiverKind::ExplicitReceiver)
	{
		if (!IsValid(Source.ExplicitReceiver)) return false;
		OutTarget.ExplicitReceiver = Source.ExplicitReceiver;
		OutTarget.bExplicitReceiverWasSet = true;
	}
	return true;
}

UGKitInputRouterComponent::FRuntimeInputRouteTarget UGKitInputRouterComponent::GetEffectiveLookRoute() const
{
	for (int32 Index = InputRouteOverrides.Num() - 1; Index >= 0; --Index)
	{
		const FInputRouteOverride& Override = InputRouteOverrides[Index];
		if (Override.bHasLook && Override.ScopeOwner.IsValid()) return Override.Look;
	}
	FRuntimeInputRouteTarget Result;
	MakeRuntimeRouteTarget(DefaultLookReceiver, Result);
	return Result;
}

UGKitInputRouterComponent::FRuntimeInputRouteTarget UGKitInputRouterComponent::GetEffectiveZoomRoute() const
{
	for (int32 Index = InputRouteOverrides.Num() - 1; Index >= 0; --Index)
	{
		const FInputRouteOverride& Override = InputRouteOverrides[Index];
		if (Override.bHasZoom && Override.ScopeOwner.IsValid()) return Override.Zoom;
	}
	FRuntimeInputRouteTarget Result;
	MakeRuntimeRouteTarget(DefaultZoomReceiver, Result);
	return Result;
}

UObject* UGKitInputRouterComponent::GetEffectiveLookReceiver() const
{
	const FRuntimeInputRouteTarget Target = GetEffectiveLookRoute();
	APlayerController* Controller = GetLocalPlayerController();
	switch (Target.Kind)
	{
	case EGKitInputReceiverKind::Controller: return Controller;
	case EGKitInputReceiverKind::CurrentPawn: return IsValid(Controller) ? Controller->GetPawn() : nullptr;
	case EGKitInputReceiverKind::ExplicitReceiver: return Target.ExplicitReceiver.Get();
	case EGKitInputReceiverKind::ActiveGKitRig: return ResolveActiveGKitRig(TEXT("Look"));
	default: return nullptr;
	}
}

UObject* UGKitInputRouterComponent::GetEffectiveZoomReceiver() const
{
	const FRuntimeInputRouteTarget Target = GetEffectiveZoomRoute();
	APlayerController* Controller = GetLocalPlayerController();
	switch (Target.Kind)
	{
	case EGKitInputReceiverKind::Controller: return Controller;
	case EGKitInputReceiverKind::CurrentPawn: return IsValid(Controller) ? Controller->GetPawn() : nullptr;
	case EGKitInputReceiverKind::ExplicitReceiver: return Target.ExplicitReceiver.Get();
	case EGKitInputReceiverKind::ActiveGKitRig: return ResolveActiveGKitRig(TEXT("Zoom"));
	default: return nullptr;
	}
}

UGKitCameraOperatorComponent* UGKitInputRouterComponent::ResolveActiveGKitRig(const FName Channel) const
{
	APlayerController* Controller = GetLocalPlayerController();
	if (!IsValid(Controller))
	{
		const FString Signature = FString::Printf(TEXT("active-rig-%s-no-controller"), *Channel.ToString());
		WarnRouteOnce(Signature, TEXT("Input Router Active GKit Rig route has no local PlayerController; the event is blocked without fallback."));
		return nullptr;
	}

	AGKitCameraDirector* Director = Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	if (!IsValid(Director))
	{
		const FString Signature = FString::Printf(TEXT("active-rig-%s-no-director"), *Channel.ToString());
		WarnRouteOnce(Signature, TEXT("Input Router Active GKit Rig route requires the local PlayerController's GKit Camera Director; the event is blocked without fallback."));
		return nullptr;
	}

	UGKitCameraOperatorComponent* Operator = Director->GetActiveOperator();
	if (!IsValid(Operator))
	{
		const FString Signature = FString::Printf(TEXT("active-rig-%s-no-operator"), *Channel.ToString());
		WarnRouteOnce(Signature, TEXT("Input Router Active GKit Rig route has no visible active GKit Camera Operator (simple camera, no active rig, or external ViewTarget takeover); the event is blocked without fallback."));
		return nullptr;
	}
	return Operator;
}

bool UGKitInputRouterComponent::SetDefaultLookReceiver(const FGKitInputReceiverTarget& Target)
{
	FRuntimeInputRouteTarget RuntimeTarget;
	if (!MakeRuntimeRouteTarget(Target, RuntimeTarget)) return false;
	if (Target.Kind == EGKitInputReceiverKind::ExplicitReceiver
		&& !Target.ExplicitReceiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass())
		&& !Target.ExplicitReceiver->GetClass()->ImplementsInterface(UGKitCameraLookReceiver::StaticClass())) return false;
	DefaultLookReceiver = Target;
	return true;
}

bool UGKitInputRouterComponent::SetDefaultZoomReceiver(const FGKitInputReceiverTarget& Target)
{
	FRuntimeInputRouteTarget RuntimeTarget;
	if (!MakeRuntimeRouteTarget(Target, RuntimeTarget)) return false;
	if (Target.Kind == EGKitInputReceiverKind::ExplicitReceiver
		&& !Target.ExplicitReceiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass())) return false;
	DefaultZoomReceiver = Target;
	return true;
}

FGuid UGKitInputRouterComponent::PushLookReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target)
{
	return PushRouteOverride(ScopeOwner, &Target, nullptr);
}

FGuid UGKitInputRouterComponent::PushZoomReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target)
{
	return PushRouteOverride(ScopeOwner, nullptr, &Target);
}

FGuid UGKitInputRouterComponent::PushCameraControl(UObject* ScopeOwner, UGKitCameraOperatorComponent* Operator)
{
	if (!IsValid(Operator)) return FGuid();
	FGKitInputReceiverTarget Target;
	Target.Kind = EGKitInputReceiverKind::ExplicitReceiver;
	Target.ExplicitReceiver = Operator;
	return PushRouteOverride(ScopeOwner, &Target, &Target);
}

FGuid UGKitInputRouterComponent::PushRouteOverride(UObject* ScopeOwner,
	const FGKitInputReceiverTarget* LookTarget, const FGKitInputReceiverTarget* ZoomTarget)
{
	if (!IsValid(ScopeOwner) || (!LookTarget && !ZoomTarget)) return FGuid();
	FInputRouteOverride Override;
	Override.Handle = FGuid::NewGuid();
	Override.ScopeOwner = ScopeOwner;
	Override.bHasLook = LookTarget != nullptr;
	Override.bHasZoom = ZoomTarget != nullptr;
	if (LookTarget && (!MakeRuntimeRouteTarget(*LookTarget, Override.Look)
		|| (LookTarget->Kind == EGKitInputReceiverKind::ExplicitReceiver
			&& !LookTarget->ExplicitReceiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass())
			&& !LookTarget->ExplicitReceiver->GetClass()->ImplementsInterface(UGKitCameraLookReceiver::StaticClass())))) return FGuid();
	if (ZoomTarget && (!MakeRuntimeRouteTarget(*ZoomTarget, Override.Zoom)
		|| (ZoomTarget->Kind == EGKitInputReceiverKind::ExplicitReceiver
			&& !ZoomTarget->ExplicitReceiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass())))) return FGuid();
	if (AActor* OwnerActor = Cast<AActor>(ScopeOwner)) Override.ScopeOwnerActor = OwnerActor;
	else if (const UActorComponent* OwnerComponent = Cast<UActorComponent>(ScopeOwner)) Override.ScopeOwnerActor = OwnerComponent->GetOwner();
	const FGuid Handle = Override.Handle;
	InputRouteOverrides.Add(MoveTemp(Override));
	RefreshRouteOwnerBindings();
	return Handle;
}

bool UGKitInputRouterComponent::ReleaseInputRoute(const FGuid RouteHandle)
{
	if (!RouteHandle.IsValid()) return false;
	const int32 Removed = InputRouteOverrides.RemoveAll([RouteHandle](const FInputRouteOverride& Entry)
	{
		return Entry.Handle == RouteHandle;
	});
	if (Removed > 0) RefreshRouteOwnerBindings();
	return Removed > 0;
}

void UGKitInputRouterComponent::CompactInputRouteOverrides()
{
	const int32 Removed = InputRouteOverrides.RemoveAll([](const FInputRouteOverride& Entry)
	{
		return !Entry.ScopeOwner.IsValid();
	});
	if (Removed > 0) RefreshRouteOwnerBindings();
}

void UGKitInputRouterComponent::RefreshRouteOwnerBindings()
{
	TSet<TWeakObjectPtr<AActor>> DesiredOwners;
	const auto AddActorOrComponentOwner = [&DesiredOwners](UObject* Object)
	{
		if (AActor* Actor = Cast<AActor>(Object); IsValid(Actor)) DesiredOwners.Add(Actor);
		else if (const UActorComponent* Component = Cast<UActorComponent>(Object))
			if (IsValid(Component->GetOwner())) DesiredOwners.Add(Component->GetOwner());
	};
	for (const FInputRouteOverride& Entry : InputRouteOverrides)
	{
		if (Entry.ScopeOwner.IsValid() && Entry.ScopeOwnerActor.IsValid()) DesiredOwners.Add(Entry.ScopeOwnerActor);
		if (Entry.bHasLook && Entry.Look.bExplicitReceiverWasSet)
			AddActorOrComponentOwner(Entry.Look.ExplicitReceiver.Get());
		if (Entry.bHasZoom && Entry.Zoom.bExplicitReceiverWasSet)
			AddActorOrComponentOwner(Entry.Zoom.ExplicitReceiver.Get());
	}
	for (auto It = InputRouteOwnerActors.CreateIterator(); It; ++It)
	{
		if (!DesiredOwners.Contains(*It))
		{
			if (AActor* Actor = It->Get()) Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleInputRouteOwnerEndPlay);
			It.RemoveCurrent();
		}
	}
	for (const TWeakObjectPtr<AActor>& OwnerActor : DesiredOwners)
	{
		if (!InputRouteOwnerActors.Contains(OwnerActor))
		{
			if (AActor* Actor = OwnerActor.Get()) Actor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleInputRouteOwnerEndPlay);
			InputRouteOwnerActors.Add(OwnerActor);
		}
	}
}

void UGKitInputRouterComponent::HandleInputRouteOwnerEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	const auto ReceiverOwnedByActor = [Actor](const FRuntimeInputRouteTarget& Target)
	{
		UObject* Receiver = Target.ExplicitReceiver.Get(true);
		if (Receiver == Actor) return true;
		if (const UActorComponent* Component = Cast<UActorComponent>(Receiver))
			return Component->GetOwner() == Actor;
		return false;
	};
	InputRouteOverrides.RemoveAll([Actor, &ReceiverOwnedByActor](const FInputRouteOverride& Entry)
	{
		return Entry.ScopeOwnerActor.Get(true) == Actor || Entry.ScopeOwner.Get(true) == Actor
			|| (Entry.bHasLook && ReceiverOwnedByActor(Entry.Look))
			|| (Entry.bHasZoom && ReceiverOwnedByActor(Entry.Zoom));
	});
	RefreshRouteOwnerBindings();
}

void UGKitInputRouterComponent::WarnRouteOnce(const FString& Signature, const TCHAR* Message) const
{
	if (ReportedRouteWarnings.Contains(Signature)) return;
	ReportedRouteWarnings.Add(Signature);
	UE_LOG(LogGKitInputRouter, Warning, TEXT("%s"), Message);
}

void UGKitInputRouterComponent::ApplyControllerLook(APlayerController* PlayerController, FVector2D DeltaDegrees) const
{
	if (!IsValid(PlayerController)) return;
	float LegacyYawScale = 1.0f;
	float LegacyPitchScale = 1.0f;
	if (GetDefault<UInputSettings>()->bEnableLegacyInputScales)
	{
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		LegacyYawScale = PlayerController->GetDeprecatedInputYawScale();
		LegacyPitchScale = PlayerController->GetDeprecatedInputPitchScale();
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}
	const auto RemoveLegacyScale = [](const float Value, const float Scale)
	{
		return FMath::IsFinite(Value) && FMath::IsFinite(Scale) && !FMath::IsNearlyZero(Scale)
			? Value / Scale : 0.0f;
	};
	PlayerController->AddYawInput(RemoveLegacyScale(DeltaDegrees.X, LegacyYawScale));
	PlayerController->AddPitchInput(RemoveLegacyScale(DeltaDegrees.Y, LegacyPitchScale));
}

void UGKitInputRouterComponent::DispatchLook(const FVector2D DeltaDegrees)
{
	CompactInputRouteOverrides();
	const FRuntimeInputRouteTarget Target = GetEffectiveLookRoute();
	APlayerController* Controller = GetLocalPlayerController();
	UObject* Receiver = nullptr;
	switch (Target.Kind)
	{
	case EGKitInputReceiverKind::Controller:
		ApplyControllerLook(Controller, DeltaDegrees);
		return;
	case EGKitInputReceiverKind::CurrentPawn:
		Receiver = IsValid(Controller) ? Controller->GetPawn() : nullptr;
		break;
	case EGKitInputReceiverKind::ExplicitReceiver:
		Receiver = Target.ExplicitReceiver.Get();
		if (!IsValid(Receiver))
		{
			WarnRouteOnce(TEXT("look-explicit-expired"), TEXT("Input Router's explicit Look receiver is invalid; the current route blocks Look without falling back to Controller."));
			return;
		}
		break;
	case EGKitInputReceiverKind::ActiveGKitRig:
	{
		UGKitCameraOperatorComponent* Operator = ResolveActiveGKitRig(TEXT("Look"));
		if (!IsValid(Operator)) return;
		const bool bOperatorAcceptsLook = Operator->GetAimMode() == EGKitCameraAimMode::Controlled
			|| (Operator->GetAimMode() == EGKitCameraAimMode::LookAtFocus && Operator->UsesOperatorArmOrbit());
		if (!bOperatorAcceptsLook)
		{
			const FString Signature = FString::Printf(TEXT("active-rig-look-unsupported|%s"), *GetNameSafe(Operator));
			WarnRouteOnce(Signature, TEXT("Input Router Look targets the Active GKit Rig, but this Operator cannot accept Look input. Select Camera Orientation Source = Controlled, or select Look At Aim Target with SpringArm Override for orbit control."));
			return;
		}
		Receiver = Operator;
		break;
	}
	default:
		return;
	}
	if (IsValid(Receiver) && Receiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass()))
	{
		IGKitInputReceiver::Execute_ReceiveLook(Receiver, DeltaDegrees);
		return;
	}
	if (IsValid(Receiver) && Receiver->GetClass()->ImplementsInterface(UGKitCameraLookReceiver::StaticClass()))
	{
		IGKitCameraLookReceiver::Execute_ReceiveCameraLook(Receiver, DeltaDegrees);
		return;
	}
	const FString Signature = FString::Printf(TEXT("look-receiver-missing|%s"), *GetNameSafe(Receiver));
	const FString Message = FString::Printf(TEXT("Input Router Look receiver %s does not implement GKit Input Receiver; no fallback was selected."), *GetNameSafe(Receiver));
	WarnRouteOnce(Signature, *Message);
}

void UGKitInputRouterComponent::DispatchZoom(const float Axis)
{
	CompactInputRouteOverrides();
	const FRuntimeInputRouteTarget Target = GetEffectiveZoomRoute();
	APlayerController* Controller = GetLocalPlayerController();
	UObject* Receiver = nullptr;
	switch (Target.Kind)
	{
	case EGKitInputReceiverKind::Controller:
		WarnRouteOnce(TEXT("zoom-controller-unsupported"), TEXT("Input Router Zoom route is set to Player Controller, which has no native Zoom input API; use Current Pawn or an explicit GKit Input Receiver."));
		return;
	case EGKitInputReceiverKind::CurrentPawn:
		Receiver = IsValid(Controller) ? Controller->GetPawn() : nullptr;
		break;
	case EGKitInputReceiverKind::ExplicitReceiver:
		Receiver = Target.ExplicitReceiver.Get();
		if (!IsValid(Receiver))
		{
			WarnRouteOnce(TEXT("zoom-explicit-expired"), TEXT("Input Router's explicit Zoom receiver is invalid; the current route blocks Zoom without falling back."));
			return;
		}
		break;
	case EGKitInputReceiverKind::ActiveGKitRig:
	{
		UGKitCameraOperatorComponent* Operator = ResolveActiveGKitRig(TEXT("Zoom"));
		if (!IsValid(Operator)) return;
		if (!Operator->GetSpringArm())
		{
			const FString Signature = FString::Printf(TEXT("active-rig-zoom-no-arm|%s"), *GetNameSafe(Operator));
			WarnRouteOnce(Signature, TEXT("Input Router Zoom targets the Active GKit Rig, but its Camera Operator has no GKit Spring Arm; the event is ignored."));
			return;
		}
		Receiver = Operator;
		break;
	}
	default:
		return;
	}
	if (IsValid(Receiver) && Receiver->GetClass()->ImplementsInterface(UGKitInputReceiver::StaticClass()))
	{
		IGKitInputReceiver::Execute_ReceiveZoom(Receiver, Axis);
		return;
	}
	const FString Signature = FString::Printf(TEXT("zoom-receiver-missing|%s"), *GetNameSafe(Receiver));
	const FString Message = FString::Printf(TEXT("Input Router Zoom receiver %s does not implement GKit Input Receiver; no fallback was selected."), *GetNameSafe(Receiver));
	WarnRouteOnce(Signature, *Message);
}

void UGKitInputRouterComponent::RefreshLoadingConfirmBinding(const EGKitApplicationPhase Phase)
{
	APlayerController* PlayerController = GetLocalPlayerController();
	UEnhancedInputComponent* EnhancedInput = PlayerController
		? Cast<UEnhancedInputComponent>(PlayerController->InputComponent)
		: nullptr;
	UInputAction* DesiredAction = Phase == EGKitApplicationPhase::Loading && ActiveInputProfile
		? ActiveInputProfile->ConfirmAction.LoadSynchronous()
		: nullptr;

	if (bHasLoadingConfirmBinding
		&& LoadingConfirmInputComponent.Get() == EnhancedInput
		&& LoadingConfirmAction.Get() == DesiredAction)
	{
		return;
	}

	RemoveLoadingConfirmBinding();
	if (!EnhancedInput || !DesiredAction)
	{
		return;
	}

	const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(
		DesiredAction,
		ETriggerEvent::Started,
		this,
		&ThisClass::HandleLoadingConfirmAction);
	LoadingConfirmInputComponent = EnhancedInput;
	LoadingConfirmAction = DesiredAction;
	LoadingConfirmBindingHandle = Binding.GetHandle();
	bHasLoadingConfirmBinding = true;
}

void UGKitInputRouterComponent::RemoveLoadingConfirmBinding()
{
	if (bHasLoadingConfirmBinding)
	{
		if (UEnhancedInputComponent* EnhancedInput = LoadingConfirmInputComponent.Get())
		{
			EnhancedInput->RemoveBindingByHandle(LoadingConfirmBindingHandle);
		}
	}

	LoadingConfirmInputComponent.Reset();
	LoadingConfirmAction.Reset();
	LoadingConfirmBindingHandle = 0;
	bHasLoadingConfirmBinding = false;
}

void UGKitInputRouterComponent::RefreshGameplayBackBinding(const EGKitApplicationPhase Phase)
{
	APlayerController* PlayerController = GetLocalPlayerController();
	UEnhancedInputComponent* EnhancedInput = PlayerController
		? Cast<UEnhancedInputComponent>(PlayerController->InputComponent)
		: nullptr;
	const bool bBackInputPhase = Phase == EGKitApplicationPhase::Gameplay
		|| Phase == EGKitApplicationPhase::Paused;
	UInputAction* DesiredAction = bBackInputPhase
		&& ActiveInputProfile
		? ActiveInputProfile->BackAction.LoadSynchronous()
		: nullptr;

	if (bHasGameplayBackBinding
		&& GameplayBackInputComponent.Get() == EnhancedInput
		&& GameplayBackAction.Get() == DesiredAction)
	{
		return;
	}

	RemoveGameplayBackBinding();
	if (!EnhancedInput || !DesiredAction)
	{
		return;
	}

	const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(
		DesiredAction,
		ETriggerEvent::Started,
		this,
		&ThisClass::HandleGameplayBackAction);
	GameplayBackInputComponent = EnhancedInput;
	GameplayBackAction = DesiredAction;
	GameplayBackBindingHandle = Binding.GetHandle();
	bHasGameplayBackBinding = true;
}

void UGKitInputRouterComponent::RemoveGameplayBackBinding()
{
	if (bHasGameplayBackBinding)
	{
		if (UEnhancedInputComponent* EnhancedInput = GameplayBackInputComponent.Get())
		{
			EnhancedInput->RemoveBindingByHandle(GameplayBackBindingHandle);
		}
	}

	GameplayBackInputComponent.Reset();
	GameplayBackAction.Reset();
	GameplayBackBindingHandle = 0;
	bHasGameplayBackBinding = false;
}

void UGKitInputRouterComponent::WarnConfigurationOnce(const FString& Signature, const TCHAR* Message)
{
	if (!ReportedConfigurationWarnings.Contains(Signature))
	{
		ReportedConfigurationWarnings.Add(Signature);
		UE_LOG(LogGKitInputRouter, Warning, TEXT("%s"), Message);
	}
}

void UGKitInputRouterComponent::ReconcileMappingContexts(
	const EGKitApplicationPhase Phase,
	const FGKitUIFlowPolicy& Policy,
	const bool bHasActiveFlowEntry)
{
	const bool bOldCameraInputAvailable = bCameraInputAvailable;
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = CachedInputSubsystem.Get();
	if (!InputSubsystem)
	{
		RemoveManagedMappingContexts();
		SetAvailability(false, false);
		bCameraInputAvailable = false;
		return;
	}

	const bool bInspectActive = bInspectInputEnabled && Phase == EGKitApplicationPhase::Gameplay;
	const bool bCinematicInputEnabled = !CinematicInputOwners.IsEmpty();
	bool bCameraInputBlocked = false;
	bool bGameplayInputBlocked = false;
	bool bInteractionInputBlocked = false;
	for (const TPair<FGuid, FInputPolicyState>& PolicyOwner : InputPolicyOwners)
	{
		bCameraInputBlocked |= PolicyOwner.Value.bBlockCamera;
		bGameplayInputBlocked |= PolicyOwner.Value.bBlockGameplay;
		bInteractionInputBlocked |= PolicyOwner.Value.bBlockInteraction;
	}
	const bool bGameplayAvailable = Phase == EGKitApplicationPhase::Gameplay
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly
		&& !bInspectActive
		&& !bGameplayInputBlocked;
	const bool bGameplayContextAvailable = Phase == EGKitApplicationPhase::Gameplay
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly
		&& !bInspectActive;
	const bool bInteractionAvailable = Phase == EGKitApplicationPhase::Gameplay
		&& !Policy.bBlocksWorldInteraction
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly
		&& !bInspectActive
		&& !bInteractionInputBlocked;
	const bool bCameraPhaseAvailable = (Phase == EGKitApplicationPhase::Gameplay
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly)
		|| (Phase == EGKitApplicationPhase::Loading && Policy.InputMode != EGKitUIFlowInputMode::UIOnly);
	bCameraInputAvailable = !bCameraInputBlocked && bCameraPhaseAvailable;
	if (bOldCameraInputAvailable != bCameraInputAvailable)
	{
		UE_LOG(LogGKitInputRouter, Log,
			TEXT("[CameraAvailabilityChanged][Frame=%llu] Controller=%s Phase=%d Available=%d GameplayAvailable=%d Inspect=%d CinematicContext=%d CameraPolicyOwners=%d UIInputMode=%d"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetLocalPlayerController()), static_cast<int32>(Phase),
			bCameraInputAvailable, bGameplayAvailable, bInspectActive, bCinematicInputEnabled,
			InputPolicyOwners.Num(), static_cast<int32>(Policy.InputMode));
	}

	TMap<UInputMappingContext*, int32> DesiredContexts;
	const auto AddDesiredContext = [this, &DesiredContexts](UInputMappingContext* Context, const int32 Priority, const TCHAR* ContextLabel)
	{
		if (!Context)
		{
			return;
		}

		if (int32* ExistingPriority = DesiredContexts.Find(Context))
		{
			if (*ExistingPriority != Priority)
			{
				const FString Signature = FString::Printf(TEXT("context-priority|%s|%d|%d"),
					*Context->GetPathName(), *ExistingPriority, Priority);
				const FString Message = FString::Printf(
					TEXT("Input Profile assigns Mapping Context '%s' to multiple roles, including '%s', with conflicting priorities; the higher priority is used."),
					*GetNameSafe(Context), ContextLabel);
				WarnConfigurationOnce(Signature, *Message);
				*ExistingPriority = FMath::Max(*ExistingPriority, Priority);
			}
			return;
		}
		DesiredContexts.Add(Context, Priority);
	};

	if (UGKitInputProfile* Profile = ActiveInputProfile)
	{
		const bool bNeedsUIContext = Phase == EGKitApplicationPhase::Frontend
			|| Phase == EGKitApplicationPhase::Loading
			|| Phase == EGKitApplicationPhase::Paused
			|| bHasActiveFlowEntry
			|| Policy.InputMode == EGKitUIFlowInputMode::UIOnly
			|| bInspectActive;

		if (bNeedsUIContext)
		{
			AddDesiredContext(Profile->UIMappingContext.LoadSynchronous(), Profile->UIMappingPriority, TEXT("UI"));
		}
		if (bGameplayContextAvailable)
		{
			AddDesiredContext(Profile->GameplayMappingContext.LoadSynchronous(), Profile->GameplayMappingPriority, TEXT("Gameplay"));
		}
		if (Phase == EGKitApplicationPhase::Loading)
		{
			AddDesiredContext(Profile->LoadingMappingContext.LoadSynchronous(), Profile->LoadingMappingPriority, TEXT("Loading"));
		}
		if (bInspectActive)
		{
			AddDesiredContext(Profile->InspectMappingContext.LoadSynchronous(), Profile->InspectMappingPriority, TEXT("Inspect"));
		}
		if (bCinematicInputEnabled)
		{
			AddDesiredContext(Profile->CinematicMappingContext.LoadSynchronous(), Profile->CinematicMappingPriority, TEXT("Cinematic"));
		}
	}

	for (int32 Index = ManagedMappingContexts.Num() - 1; Index >= 0; --Index)
	{
		UInputMappingContext* ManagedContext = ManagedMappingContexts[Index];
		const int32* DesiredPriority = DesiredContexts.Find(ManagedContext);
		const int32* CurrentPriority = ManagedContextPriorities.Find(ManagedContext);
		if (!DesiredPriority || !CurrentPriority || *DesiredPriority != *CurrentPriority)
		{
			InputSubsystem->RemoveMappingContext(ManagedContext);
			ManagedContextPriorities.Remove(ManagedContext);
			ManagedMappingContexts.RemoveAt(Index);
		}
	}

	for (const TPair<UInputMappingContext*, int32>& Desired : DesiredContexts)
	{
		if (ManagedContextPriorities.Contains(Desired.Key))
		{
			int32 ExistingPriority = INDEX_NONE;
			const bool bHasExistingContext = InputSubsystem->HasMappingContext(Desired.Key, ExistingPriority);
			if (bHasExistingContext && ExistingPriority == Desired.Value)
			{
				continue;
			}

			// The LocalPlayer may have lost or changed a context since our last sync. Reconcile only the context we own.
			if (bHasExistingContext)
			{
				InputSubsystem->RemoveMappingContext(Desired.Key);
			}
			ManagedContextPriorities.Remove(Desired.Key);
			ManagedMappingContexts.RemoveSingle(Desired.Key);
		}

		int32 ExistingPriority = INDEX_NONE;
		if (InputSubsystem->HasMappingContext(Desired.Key, ExistingPriority))
		{
			const FString Signature = FString::Printf(TEXT("external-context|%s|%d|%d"),
				*Desired.Key->GetPathName(), ExistingPriority, Desired.Value);
			const FString Message = FString::Printf(
				TEXT("Mapping Context '%s' is already active outside GKit at priority %d; Input Router leaves it untouched (requested priority %d)."),
				*GetNameSafe(Desired.Key), ExistingPriority, Desired.Value);
			WarnConfigurationOnce(Signature, *Message);
			continue;
		}

		InputSubsystem->AddMappingContext(Desired.Key, Desired.Value);
		ManagedMappingContexts.Add(Desired.Key);
		ManagedContextPriorities.Add(Desired.Key, Desired.Value);
	}

	SetAvailability(bGameplayAvailable, bInteractionAvailable);
}

void UGKitInputRouterComponent::RemoveManagedMappingContexts()
{
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = CachedInputSubsystem.Get())
	{
		for (UInputMappingContext* Context : ManagedMappingContexts)
		{
			if (Context)
			{
				InputSubsystem->RemoveMappingContext(Context);
			}
		}
	}
	ManagedMappingContexts.Reset();
	ManagedContextPriorities.Reset();
}

void UGKitInputRouterComponent::SetAvailability(const bool bGameplayAvailable, const bool bInteractionAvailable)
{
	UpdateOwnedMoveInputBlock(GetLocalPlayerController(), !bGameplayAvailable);
	const bool bOldGameplayAvailable = bGameplayInputAvailable;
	const bool bOldInteractionAvailable = bWorldInteractionAvailable;
	if (!bHasPublishedAvailability || bGameplayInputAvailable != bGameplayAvailable)
	{
		bGameplayInputAvailable = bGameplayAvailable;
		OnGameplayInputAvailabilityChanged.Broadcast(bGameplayInputAvailable);
	}
	if (!bHasPublishedAvailability || bWorldInteractionAvailable != bInteractionAvailable)
	{
		bWorldInteractionAvailable = bInteractionAvailable;
		OnWorldInteractionAvailabilityChanged.Broadcast(bWorldInteractionAvailable);
	}
	bHasPublishedAvailability = true;
	if (bOldGameplayAvailable != bGameplayAvailable || bOldInteractionAvailable != bInteractionAvailable)
	{
		UE_LOG(LogGKitInputRouter, Log,
			TEXT("[AvailabilityChanged][Frame=%llu] Controller=%s Phase=%d Gameplay=%d Camera=%d WorldInteraction=%d Inspect=%d CinematicOwners=%d PolicyOwners=%d UIInputMode=%d UIBlocksWorld=%d"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetLocalPlayerController()),
			static_cast<int32>(ApplicationSubsystem.IsValid() ? ApplicationSubsystem->GetApplicationPhase() : EGKitApplicationPhase::Boot),
			bGameplayInputAvailable, bCameraInputAvailable, bWorldInteractionAvailable, bInspectInputEnabled,
			CinematicInputOwners.Num(), InputPolicyOwners.Num(),
			static_cast<int32>(UIFlowSubsystem.IsValid() ? UIFlowSubsystem->GetEffectivePolicy().InputMode : EGKitUIFlowInputMode::GameAndUI),
			UIFlowSubsystem.IsValid() && UIFlowSubsystem->GetEffectivePolicy().bBlocksWorldInteraction);
	}
}

void UGKitInputRouterComponent::UpdateOwnedMoveInputBlock(
	APlayerController* PlayerController, const bool bShouldBlock)
{
	APlayerController* PreviousController = MoveBlockController.Get();
	if (PreviousController != PlayerController)
	{
		if (IsValid(PreviousController) && bOwnsMoveIgnoreCount)
		{
			PreviousController->SetIgnoreMoveInput(false);
		}
		MoveBlockController = PlayerController;
		bOwnsMoveIgnoreCount = false;
	}

	if (!IsValid(PlayerController)) return;
	if (bShouldBlock && !bOwnsMoveIgnoreCount)
	{
		PlayerController->SetIgnoreMoveInput(true);
		bOwnsMoveIgnoreCount = true;
	}
	else if (!bShouldBlock && bOwnsMoveIgnoreCount)
	{
		PlayerController->SetIgnoreMoveInput(false);
		bOwnsMoveIgnoreCount = false;
	}
}

void UGKitInputRouterComponent::ApplyCursorVisibility(
	const EGKitApplicationPhase Phase,
	const FGKitUIFlowPolicy& Policy,
	const bool bHasActiveFlowEntry)
{
	APlayerController* PlayerController = GetLocalPlayerController();
	if (!PlayerController)
	{
		return;
	}

	const bool bShowCursor = Phase == EGKitApplicationPhase::Frontend
		|| Phase == EGKitApplicationPhase::Loading
		|| Phase == EGKitApplicationPhase::Paused
		|| bHasActiveFlowEntry
		|| Policy.InputMode == EGKitUIFlowInputMode::UIOnly
		|| bInspectInputEnabled;

	PlayerController->bShowMouseCursor = bShowCursor;
	PlayerController->bEnableClickEvents = bShowCursor;
	PlayerController->bEnableMouseOverEvents = bShowCursor;
	// CommonUI's Action Router remains the sole owner of FInputModeGameAndUI and mouse capture policy.
}

void UGKitInputRouterComponent::RestoreControllerInputState()
{
	if (!bCapturedControllerInputState)
	{
		return;
	}
	if (APlayerController* PlayerController = GetLocalPlayerController())
	{
		PlayerController->bShowMouseCursor = bPreviousShowMouseCursor;
		PlayerController->bEnableClickEvents = bPreviousEnableClickEvents;
		PlayerController->bEnableMouseOverEvents = bPreviousEnableMouseOverEvents;
	}
	bCapturedControllerInputState = false;
}

void UGKitInputRouterComponent::HandleApplicationPhaseChanged(EGKitApplicationPhase)
{
	RefreshInputRouting();
}

void UGKitInputRouterComponent::HandleEffectivePolicyChanged(FGKitUIFlowPolicy, bool)
{
	RefreshInputRouting();
}

void UGKitInputRouterComponent::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	// Context ownership is LocalPlayer-scoped; refreshing after possession keeps the new Pawn in sync without re-adding duplicates.
	RefreshInputRouting();
	APlayerController* PlayerController = GetLocalPlayerController();
	UInputMappingContext* GameplayContext = ActiveInputProfile ? ActiveInputProfile->GameplayMappingContext.LoadSynchronous() : nullptr;
	UInputMappingContext* UIContext = ActiveInputProfile ? ActiveInputProfile->UIMappingContext.LoadSynchronous() : nullptr;
	int32 GameplayPriority = INDEX_NONE;
	int32 UIPriority = INDEX_NONE;
	const bool bHasGameplayContext = CachedInputSubsystem.IsValid() && GameplayContext
		&& CachedInputSubsystem->HasMappingContext(GameplayContext, GameplayPriority);
	const bool bHasUIContext = CachedInputSubsystem.IsValid() && UIContext
		&& CachedInputSubsystem->HasMappingContext(UIContext, UIPriority);
	UE_LOG(LogGKitInputRouter, Log,
		TEXT("[PossessChanged][Frame=%llu] Old=%s New=%s Controller=%s ControllerPawn=%s PCInput=%s/%p Profile=%s GameplayContext=%s(%d,Priority=%d) UIContext=%s(%d,Priority=%d) OwnedContexts=%d CameraInput=%d GameplayInput=%d WorldInteraction=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(OldPawn), *GetNameSafe(NewPawn), *GetNameSafe(PlayerController),
		*GetNameSafe(PlayerController ? PlayerController->GetPawn() : nullptr),
		*GetNameSafe(PlayerController ? PlayerController->InputComponent : nullptr),
		static_cast<const void*>(PlayerController ? PlayerController->InputComponent : nullptr), *GetNameSafe(ActiveInputProfile),
		*GetNameSafe(GameplayContext), bHasGameplayContext, GameplayPriority, *GetNameSafe(UIContext), bHasUIContext, UIPriority,
		ManagedMappingContexts.Num(), bCameraInputAvailable, bGameplayInputAvailable, bWorldInteractionAvailable);
}

void UGKitInputRouterComponent::HandleLoadingConfirmAction(const FInputActionValue&)
{
	if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
	{
		if (Application->GetApplicationPhase() == EGKitApplicationPhase::Loading)
		{
			// The Application Subsystem owns the readiness gate and departure lifecycle.
			Application->ContinueAfterLoad();
		}
	}
}

void UGKitInputRouterComponent::HandleGameplayBackAction(const FInputActionValue&)
{
	if (!ApplicationSubsystem.IsValid() || !UIFlowSubsystem.IsValid())
	{
		return;
	}

	const EGKitApplicationPhase Phase = ApplicationSubsystem->GetApplicationPhase();
	if ((Phase != EGKitApplicationPhase::Gameplay && Phase != EGKitApplicationPhase::Paused)
		|| !CinematicInputOwners.IsEmpty())
	{
		return;
	}

	// CommonUI consumes Back for active widgets first. If the profile action reaches Enhanced Input,
	// delegate active-stack handling to UI Flow and use the Root only when both stacks are empty.
	if (UIFlowSubsystem->RequestBack())
	{
		return;
	}

	if (Phase != EGKitApplicationPhase::Gameplay
		|| !UIFlowSubsystem->HasNoActiveEntries()
		|| UIFlowSubsystem->GetEffectivePolicy().InputMode == EGKitUIFlowInputMode::UIOnly)
	{
		return;
	}

	APlayerController* PlayerController = GetLocalPlayerController();
	UGKitUIRootHostComponent* RootHost = PlayerController
		? PlayerController->FindComponentByClass<UGKitUIRootHostComponent>()
		: nullptr;
	if (UGKitUIRootWidget* Root = RootHost ? RootHost->GetActiveUIRoot() : nullptr)
	{
		Root->HandleUnhandledBackAction();
	}
}

void UGKitInputRouterComponent::SetInspectInputEnabled(const bool bEnabled)
{
	if (bInspectInputEnabled == bEnabled)
	{
		return;
	}
	bInspectInputEnabled = bEnabled;
	RefreshInputRouting();
}

void UGKitInputRouterComponent::SetCinematicInputEnabled(const FGuid SessionOwner, const bool bEnabled)
{
	if (!SessionOwner.IsValid()) return;
	const bool bChanged = bEnabled ? !CinematicInputOwners.Contains(SessionOwner) : CinematicInputOwners.Contains(SessionOwner);
	if (!bChanged) return;
	if (bEnabled) CinematicInputOwners.Add(SessionOwner);
	else CinematicInputOwners.Remove(SessionOwner);
	RefreshInputRouting();
}

void UGKitInputRouterComponent::SetInputPolicy(const FGuid PolicyOwner, const bool bBlockCamera,
	const bool bBlockGameplay, const bool bBlockInteraction)
{
	if (!PolicyOwner.IsValid()) return;
	FInputPolicyState NewPolicy;
	NewPolicy.bBlockCamera = bBlockCamera;
	NewPolicy.bBlockGameplay = bBlockGameplay;
	NewPolicy.bBlockInteraction = bBlockInteraction;
	if (NewPolicy.IsEmpty()) InputPolicyOwners.Remove(PolicyOwner);
	else InputPolicyOwners.Add(PolicyOwner, NewPolicy);
	RefreshInputRouting();
}

void UGKitInputRouterComponent::ClearInputPolicy(const FGuid PolicyOwner)
{
	if (!PolicyOwner.IsValid()) return;
	const bool bPolicyChanged = InputPolicyOwners.Remove(PolicyOwner) > 0;
	const bool bCinematicChanged = CinematicInputOwners.Remove(PolicyOwner) > 0;
	if (bPolicyChanged || bCinematicChanged) RefreshInputRouting();
}

void UGKitInputRouterComponent::SetCameraInputBlocked(const FGuid PolicyOwner, const bool bBlocked)
{
	if (!PolicyOwner.IsValid())
	{
		return;
	}
	const FInputPolicyState* Existing = InputPolicyOwners.Find(PolicyOwner);
	const bool bChanged = !Existing || Existing->bBlockCamera != bBlocked;
	if (!bChanged)
	{
		return;
	}
	FInputPolicyState State = Existing ? *Existing : FInputPolicyState();
	State.bBlockCamera = bBlocked;
	if (State.IsEmpty()) InputPolicyOwners.Remove(PolicyOwner);
	else InputPolicyOwners.Add(PolicyOwner, State);
	RefreshInputRouting();
}

void UGKitInputRouterComponent::ClearCameraInputPolicy(const FGuid PolicyOwner)
{
	if (!PolicyOwner.IsValid()) return;
	if (FInputPolicyState* State = InputPolicyOwners.Find(PolicyOwner))
	{
		State->bBlockCamera = false;
		if (State->IsEmpty()) InputPolicyOwners.Remove(PolicyOwner);
		RefreshInputRouting();
	}
}
