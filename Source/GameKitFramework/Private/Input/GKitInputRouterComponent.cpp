#include "Input/GKitInputRouterComponent.h"

#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "Application/Configuration/GKitProjectSettings.h"
#include "Input/GKitInputProfile.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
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
	RefreshLoadingConfirmBinding(Phase);
	RefreshGameplayBackBinding(Phase);
	ReconcileMappingContexts(Phase, Policy, bHasActiveFlowEntry);
	ApplyCursorVisibility(Phase, Policy, bHasActiveFlowEntry);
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
	const bool bCinematicBlocksGameplay = bCinematicInputEnabled && bCinematicBlocksGameplayInput;
	const bool bCameraBlocksGameplay = !CameraInputBlockOwners.IsEmpty();
	const bool bGameplayAvailable = Phase == EGKitApplicationPhase::Gameplay
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly
		&& !bInspectActive
		&& !bCinematicBlocksGameplay
		&& !bCameraBlocksGameplay;
	const bool bInteractionAvailable = Phase == EGKitApplicationPhase::Gameplay
		&& !Policy.bBlocksWorldInteraction
		&& Policy.InputMode != EGKitUIFlowInputMode::UIOnly
		&& !bInspectActive
		&& !bCinematicBlocksGameplay
		&& !bCameraBlocksGameplay;
	bCameraInputAvailable = !bCameraBlocksGameplay
		&& !bCinematicBlocksGameplay
		&& (bGameplayAvailable || (Phase == EGKitApplicationPhase::Loading && Policy.InputMode != EGKitUIFlowInputMode::UIOnly));
	if (bOldCameraInputAvailable != bCameraInputAvailable)
	{
		UE_LOG(LogGKitInputRouter, Log,
			TEXT("[CameraAvailabilityChanged][Frame=%llu] Controller=%s Phase=%d Available=%d GameplayAvailable=%d Inspect=%d Cinematic=%d CameraBlockOwners=%d UIInputMode=%d"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetLocalPlayerController()), static_cast<int32>(Phase),
			bCameraInputAvailable, bGameplayAvailable, bInspectActive, bCinematicBlocksGameplay,
			CameraInputBlockOwners.Num(), static_cast<int32>(Policy.InputMode));
	}

	TMap<UInputMappingContext*, int32> DesiredContexts;
	const auto AddDesiredContext = [&DesiredContexts](UInputMappingContext* Context, const int32 Priority, const TCHAR* ContextLabel)
	{
		if (!Context)
		{
			return;
		}

		if (int32* ExistingPriority = DesiredContexts.Find(Context))
		{
			if (*ExistingPriority != Priority)
			{
				UE_LOG(LogGKitInputRouter, Error,
					TEXT("Input Profile assigns Mapping Context '%s' to role '%s' with conflicting priorities; the higher priority is used."),
					*GetNameSafe(Context), ContextLabel);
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
		if (Phase == EGKitApplicationPhase::Gameplay && bGameplayAvailable)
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
			UE_LOG(LogGKitInputRouter, Warning,
				TEXT("Mapping Context '%s' is already active outside GKit at priority %d; Input Router leaves it untouched (requested priority %d)."),
				*GetNameSafe(Desired.Key), ExistingPriority, Desired.Value);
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
			TEXT("[AvailabilityChanged][Frame=%llu] Controller=%s Phase=%d Gameplay=%d Camera=%d WorldInteraction=%d Inspect=%d Cinematic=%d CameraBlockOwners=%d UIInputMode=%d UIBlocksWorld=%d"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(GetLocalPlayerController()),
			static_cast<int32>(ApplicationSubsystem.IsValid() ? ApplicationSubsystem->GetApplicationPhase() : EGKitApplicationPhase::Boot),
			bGameplayInputAvailable, bCameraInputAvailable, bWorldInteractionAvailable, bInspectInputEnabled,
			bCinematicInputEnabled, CameraInputBlockOwners.Num(),
			static_cast<int32>(UIFlowSubsystem.IsValid() ? UIFlowSubsystem->GetEffectivePolicy().InputMode : EGKitUIFlowInputMode::GameAndUI),
			UIFlowSubsystem.IsValid() && UIFlowSubsystem->GetEffectivePolicy().bBlocksWorldInteraction);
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
		|| bCinematicInputEnabled)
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

void UGKitInputRouterComponent::SetCinematicInputEnabled(const bool bEnabled, const bool bBlockGameplayInput)
{
	if (bCinematicInputEnabled == bEnabled && (!bEnabled || bCinematicBlocksGameplayInput == bBlockGameplayInput))
	{
		return;
	}
	bCinematicInputEnabled = bEnabled;
	bCinematicBlocksGameplayInput = bEnabled && bBlockGameplayInput;
	RefreshInputRouting();
}

void UGKitInputRouterComponent::SetCameraInputBlocked(const FGuid PolicyOwner, const bool bBlocked)
{
	if (!PolicyOwner.IsValid())
	{
		return;
	}
	const bool bChanged = bBlocked ? !CameraInputBlockOwners.Contains(PolicyOwner) : CameraInputBlockOwners.Contains(PolicyOwner);
	if (!bChanged)
	{
		return;
	}
	if (bBlocked)
	{
		CameraInputBlockOwners.Add(PolicyOwner);
	}
	else
	{
		CameraInputBlockOwners.Remove(PolicyOwner);
	}
	RefreshInputRouting();
}

void UGKitInputRouterComponent::ClearCameraInputPolicy(const FGuid PolicyOwner)
{
	if (PolicyOwner.IsValid() && CameraInputBlockOwners.Remove(PolicyOwner) > 0)
	{
		RefreshInputRouting();
	}
}
