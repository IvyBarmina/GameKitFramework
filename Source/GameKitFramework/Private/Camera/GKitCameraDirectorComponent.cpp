#include "Camera/GKitCameraDirectorComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitPlayerCameraManager.h"
#include "Camera/GKitPawnCameraSourceComponent.h"
#include "Camera/GKitTargetCameraActor.h"
#include "Application/Composition/GKitApplicationSubsystem.h"
#include "EnhancedInputComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Input/GKitInputProfile.h"
#include "Input/GKitInputRouterComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieSceneSequencePlayer.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"
#include "Presentation/UI/GKitUIRootWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraDirector, Log, All);

UGKitCameraDirectorComponent::UGKitCameraDirectorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
}

void UGKitCameraDirectorComponent::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller)
	{
		SetComponentTickEnabled(false);
		return;
	}
	CameraManager = ResolveCameraManager();
	InputRouter = Controller->FindComponentByClass<UGKitInputRouterComponent>();
	if (UGameInstance* GameInstance = Controller->GetGameInstance())
	{
		ApplicationSubsystem = GameInstance->GetSubsystem<UGKitApplicationSubsystem>();
		if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
		{
			Application->OnWorldReadinessRequested.AddUniqueDynamic(this, &ThisClass::HandleWorldReadinessRequested);
		}
	}
	if (ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer())
	{
		UIFlow = LocalPlayer->GetSubsystem<UGKitUIFlowSubsystem>();
	}
	Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	FollowPawn = Controller->GetPawn();
	SyncEnhancedInputBindings();
	if (bAutoSelectCameraOnPossess && IsValid(FollowPawn.Get()) && CameraViewMode == EGKitCameraMode::None)
	{
		SelectStartupCamera(FollowPawn.Get());
	}
}

void UGKitCameraDirectorComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwningLocalController())
	{
		return;
	}
	if (!CameraManager.IsValid())
	{
		CameraManager = ResolveCameraManager();
	}
	SyncEnhancedInputBindings();
	if (bCameraReadinessRequested)
	{
		if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
		{
			if (UWorld* World = CameraReadinessWorld.Get())
			{
				const bool bWaitingForGameplayCamera = bRequireCameraForGameplayReadiness
					&& Application->GetCurrentWorldRole() == EGKitWorldRole::Gameplay;
				Application->SetReadinessBlocker(World, TEXT("GKit.CameraView"), bWaitingForGameplayCamera && !IsCameraReady());
			}
		}
	}
	if (bCinematicHandoffPending)
	{
		AGKitPlayerCameraManager* Manager = ResolveCameraManager();
		if (!Manager || CameraViewMode == EGKitCameraMode::None)
		{
			FinishCinematicHandoff(false);
		}
		else if (Manager->IsCameraTransitionComplete(CameraRequestRevision))
		{
			FinishCinematicHandoff(true);
		}
	}
	if (bFocusHandoffPending && IsCameraTransitionComplete())
	{
		CleanupRetiringFocusCamera();
		bFocusHandoffPending = false;
		ClearPresentationPolicy(FocusPolicyOwner, FocusPresentationPolicy.bHideGameplayHUD);
		FocusPolicyOwner.Invalidate();
		FocusPresentationPolicy = FGKitTemporaryCameraPolicy();
	}
	else if (IsValid(RetiringFocusCamera) && !bFocusHandoffPending && IsCameraTransitionComplete())
	{
		CleanupRetiringFocusCamera();
	}
}

void UGKitCameraDirectorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveEnhancedInputBindings();
	if (APlayerController* Controller = GetOwningLocalController())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	if (AActor* Target = CameraViewTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	if (AActor* Target = FocusViewTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	if (ALevelSequenceActor* Actor = ActiveCinematicActor.Get())
	{
		Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleCinematicActorDestroyed);
	}
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get())
	{
		Player->OnStop.RemoveDynamic(this, &ThisClass::HandleCinematicStopped);
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleCinematicFinished);
	}
	if (UGKitInputRouterComponent* Router = InputRouter.Get())
	{
		Router->ClearCameraInputPolicy(FocusPolicyOwner);
		Router->ClearCameraInputPolicy(CinematicPolicyOwner);
		Router->ClearCameraInputPolicy(HandoffPolicyOwner);
		Router->SetCinematicInputEnabled(false);
	}
	if (UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get())
	{
		Application->OnWorldReadinessRequested.RemoveDynamic(this, &ThisClass::HandleWorldReadinessRequested);
		if (bCameraReadinessRequested)
		{
			if (UWorld* World = CameraReadinessWorld.Get()) Application->SetReadinessBlocker(World, TEXT("GKit.CameraView"), false);
		}
	}
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(FocusPolicyOwner, false);
		Flow->SetTemporaryInputSuppressed(CinematicPolicyOwner, false);
		Flow->SetTemporaryInputSuppressed(HandoffPolicyOwner, false);
		if (bOwnsHiddenGameplayHUD)
		{
			if (UGKitUIRootWidget* Root = Flow->GetActiveUIRoot()) Root->SetGameplayHUDVisible(true);
		}
	}
	for (AGKitTargetCameraActor* Camera : { FollowCamera.Get(), RuntimeOrbitCamera.Get(), FocusCamera.Get(), RetiringFocusCamera.Get() })
	{
		if (IsValid(Camera) && Camera->GetOwner() == GetOwner())
		{
			Camera->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}

APlayerController* UGKitCameraDirectorComponent::GetOwningLocalController() const
{
	APlayerController* Controller = Cast<APlayerController>(GetOwner());
	return Controller && Controller->IsLocalController() ? Controller : nullptr;
}

AGKitPlayerCameraManager* UGKitCameraDirectorComponent::ResolveCameraManager() const
{
	APlayerController* Controller = GetOwningLocalController();
	return Controller ? Cast<AGKitPlayerCameraManager>(Controller->PlayerCameraManager) : nullptr;
}

bool UGKitCameraDirectorComponent::ApplyCameraViewRequest(const FViewTargetTransitionParams* TransitionOverride)
{
	AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	if (!Manager)
	{
		UE_LOG(LogGKitCameraDirector, Warning, TEXT("Camera request rejected: local PlayerController is not using AGKitPlayerCameraManager."));
		return false;
	}
	if (bCinematicActive && !bCinematicHandoffPending)
	{
		return true;
	}

	AActor* EffectiveTarget = IsValid(FocusCamera) ? FocusCamera.Get() : nullptr;
	if (!EffectiveTarget)
	{
		switch (CameraViewMode)
		{
		case EGKitCameraMode::Scene:
			EffectiveTarget = IsValid(SceneCameraSource.Get()) ? SceneCameraSource->GetOwner() : CameraViewTarget.Get();
			break;
		case EGKitCameraMode::Orbit:
			EffectiveTarget = OrbitCamera;
			break;
		case EGKitCameraMode::Follow:
			EffectiveTarget = FollowCamera;
			break;
		default:
			EffectiveTarget = CameraViewTarget.Get();
			break;
		}
	}

	if (!IsValid(EffectiveTarget))
	{
		++CameraRequestRevision;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		Manager->InvalidateViewTarget(CameraRequestRevision);
		return false;
	}
	UCameraComponent* ExplicitCameraComponent = nullptr;
	if (CameraViewMode == EGKitCameraMode::Scene && IsValid(SceneCameraSource.Get())
		&& SceneCameraSource->GetOwner() == EffectiveTarget)
	{
		ExplicitCameraComponent = SceneCameraSource.Get();
	}
	if (!Manager->RegisterCameraSource(EffectiveTarget, ExplicitCameraComponent))
	{
		return false;
	}
	if (AppliedViewTarget.Get() == EffectiveTarget && AppliedCameraComponent.Get() == ExplicitCameraComponent)
	{
		return true;
	}

	++CameraRequestRevision;
	AppliedViewTarget = EffectiveTarget;
	AppliedCameraComponent = ExplicitCameraComponent;
	const FViewTargetTransitionParams& Transition = TransitionOverride
		? *TransitionOverride
		: Manager->DefaultViewTransition;
	Manager->ApplyViewTarget(EffectiveTarget, CameraRequestRevision, Transition);
	return true;
}

bool UGKitCameraDirectorComponent::SetSceneCamera(UCameraComponent* Camera)
{
	AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	return SetSceneCameraWithTransition(Camera, Manager ? Manager->DefaultViewTransition : FViewTargetTransitionParams());
}

bool UGKitCameraDirectorComponent::SetSceneCameraWithTransition(UCameraComponent* Camera, const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	AActor* CameraOwner = IsValid(Camera) ? Camera->GetOwner() : nullptr;
	if (!Controller || !IsValid(CameraOwner) || Camera->GetWorld() != GetWorld() || CameraOwner->GetWorld() != GetWorld())
	{
		return false;
	}
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::Scene;
	CameraViewTarget = CameraOwner;
	SceneCameraSource = Camera;
	const APawn* CameraPawn = Cast<APawn>(CameraOwner);
	bSceneCameraFromPossessedPawn = CameraPawn && CameraPawn == Controller->GetPawn();
	CameraOwner->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool UGKitCameraDirectorComponent::EnsureFollowCamera(AActor* TargetActor)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller || !IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()) return false;
	if (!IsValid(FollowCamera))
	{
		UClass* CameraClass = DefaultStartupRigClass ? DefaultStartupRigClass.Get() : AGKitTargetCameraActor::StaticClass();
		const AGKitTargetCameraActor* Defaults = CameraClass->GetDefaultObject<AGKitTargetCameraActor>();
		FActorSpawnParameters Params;
		Params.Owner = Controller;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FollowCamera = GetWorld()->SpawnActor<AGKitTargetCameraActor>(CameraClass, TargetActor->GetActorLocation(), Defaults->GetInitialCameraRotation(), Params);
	}
	if (!IsValid(FollowCamera)) return false;
	if (FollowCamera->GetTarget() != TargetActor) FollowCamera->SetTarget(TargetActor, true);
	return FollowCamera->HasValidTarget();
}

bool UGKitCameraDirectorComponent::FollowActor(AActor* TargetActor, const FViewTargetTransitionParams& Transition)
{
	if (!EnsureFollowCamera(TargetActor)) return false;
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::Follow;
	CameraViewTarget = TargetActor;
	SceneCameraSource.Reset();
	bSceneCameraFromPossessedPawn = false;
	TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool UGKitCameraDirectorComponent::SetOrbitCamera(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera)
{
	AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	return SetOrbitCameraWithTransition(TargetActor, AuthoredCamera,
		Manager ? Manager->DefaultViewTransition : FViewTargetTransitionParams());
}

bool UGKitCameraDirectorComponent::SetOrbitCameraWithTransition(AActor* TargetActor,
	AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	const bool bHasTarget = IsValid(TargetActor) && TargetActor->GetWorld() == GetWorld();
	const bool bHasAuthoredCamera = IsValid(AuthoredCamera) && AuthoredCamera->GetWorld() == GetWorld();
	if (!Controller || (!bHasTarget && !bHasAuthoredCamera) || (bHasTarget && bHasAuthoredCamera && TargetActor == AuthoredCamera)) return false;

	AGKitTargetCameraActor* RequestedCamera = bHasAuthoredCamera ? AuthoredCamera : RuntimeOrbitCamera.Get();
	if (!IsValid(RequestedCamera))
	{
		UClass* CameraClass = OrbitCameraClass ? OrbitCameraClass.Get() : AGKitTargetCameraActor::StaticClass();
		const AGKitTargetCameraActor* Defaults = CameraClass->GetDefaultObject<AGKitTargetCameraActor>();
		const FVector SpawnLocation = bHasTarget ? TargetActor->GetActorLocation() : FVector::ZeroVector;
		FActorSpawnParameters Params;
		Params.Owner = Controller;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		RequestedCamera = GetWorld()->SpawnActor<AGKitTargetCameraActor>(CameraClass, SpawnLocation, Defaults->GetInitialCameraRotation(), Params);
		RuntimeOrbitCamera = RequestedCamera;
	}
	if (!IsValid(RequestedCamera)) return false;
	if (bHasTarget && RequestedCamera->GetTarget() != TargetActor)
	{
		if (bHasAuthoredCamera) RequestedCamera->SetTargetFromAuthoredCamera(TargetActor);
		else RequestedCamera->SetTarget(TargetActor, true);
	}
	else if (!bHasTarget && bHasAuthoredCamera)
	{
		RequestedCamera->SetOrbitPivotToCurrentLocation();
	}
	if (!RequestedCamera->HasValidTarget() || (bHasTarget && RequestedCamera->GetTarget() != TargetActor)) return false;

	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	OrbitCamera = RequestedCamera;
	CameraViewMode = EGKitCameraMode::Orbit;
	CameraViewTarget = bHasTarget ? TargetActor : RequestedCamera;
	SceneCameraSource.Reset();
	bSceneCameraFromPossessedPawn = false;
	if (bHasTarget) TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool UGKitCameraDirectorComponent::RequestCameraActor(AActor* CameraActor, const FViewTargetTransitionParams& Transition)
{
	if (!GetOwningLocalController() || !IsValid(CameraActor) || CameraActor->GetWorld() != GetWorld()) return false;
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::Scene;
	CameraViewTarget = CameraActor;
	SceneCameraSource.Reset();
	bSceneCameraFromPossessedPawn = false;
	CameraActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

AActor* UGKitCameraDirectorComponent::GetCurrentCameraTarget() const
{
	if (ActiveFocusHandle.IsValid()) return FocusViewTarget.Get();
	if (CameraViewMode == EGKitCameraMode::Scene)
	{
		const UCameraComponent* Camera = SceneCameraSource.Get();
		return IsValid(Camera) ? Camera->GetOwner() : CameraViewTarget.Get();
	}
	return CameraViewTarget.Get();
}

AActor* UGKitCameraDirectorComponent::GetActiveCameraSource() const
{
	if (IsValid(FocusCamera)) return FocusCamera;
	if (CameraViewMode == EGKitCameraMode::Follow) return FollowCamera;
	if (CameraViewMode == EGKitCameraMode::Orbit) return OrbitCamera;
	return CameraViewTarget.Get();
}

bool UGKitCameraDirectorComponent::SnapCameraToTarget(const FViewTargetTransitionParams& Transition)
{
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->SnapToTarget();
	return ApplyCameraViewRequest(&Transition);
}

AGKitTargetCameraActor* UGKitCameraDirectorComponent::GetActiveTargetCamera() const
{
	if (IsValid(FocusCamera)) return FocusCamera;
	if (CameraViewMode == EGKitCameraMode::Orbit) return OrbitCamera;
	if (CameraViewMode == EGKitCameraMode::Follow) return FollowCamera;
	return nullptr;
}

void UGKitCameraDirectorComponent::AddOrbitInput(const FVector2D Axis)
{
	if (CameraViewMode != EGKitCameraMode::Orbit || !InputRouter.IsValid() || !InputRouter->IsCameraInputAvailable()) return;
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddOrbitInput(Axis);
}

void UGKitCameraDirectorComponent::AddCameraZoomInput(const float Axis)
{
	if (!InputRouter.IsValid() || !InputRouter->IsCameraInputAvailable()) return;
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddZoomInput(Axis);
}

bool UGKitCameraDirectorComponent::IsCameraReady() const
{
	const AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	return Manager && Manager->IsCameraViewReady(CameraRequestRevision);
}

bool UGKitCameraDirectorComponent::IsCameraTransitionComplete() const
{
	const AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	return Manager && Manager->IsCameraTransitionComplete(CameraRequestRevision);
}

FString UGKitCameraDirectorComponent::GetCameraReadinessDiagnostic() const
{
	const AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	return Manager ? Manager->GetReadinessDiagnostic(CameraRequestRevision) : TEXT("GKit Player Camera Manager unavailable");
}

bool UGKitCameraDirectorComponent::MoveCameraRigToActor(AActor* TargetActor, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid)
{
	return CreateTemporaryCameraView(TargetActor, nullptr, ZoomDistance, Transition, Policy, OutTemporaryCameraGuid);
}

bool UGKitCameraDirectorComponent::MoveCameraRigToLocation(const FVector WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid)
{
	return CreateTemporaryCameraView(nullptr, &WorldLocation, ZoomDistance, Transition, Policy, OutTemporaryCameraGuid);
}

bool UGKitCameraDirectorComponent::CreateTemporaryCameraView(AActor* TargetActor, const FVector* WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid)
{
	OutGuid.Invalidate();
	const bool bActorTarget = IsValid(TargetActor) && TargetActor->GetWorld() == GetWorld();
	const bool bLocationTarget = WorldLocation && !WorldLocation->ContainsNaN();
	if (!GetOwningLocalController() || (!bActorTarget && !bLocationTarget) || ActiveFocusHandle.IsValid()
		|| IsValid(RetiringFocusCamera) || bCinematicHandoffPending || bCinematicActive)
	{
		return false;
	}
	AGKitTargetCameraActor* BaseCamera = GetActiveTargetCamera();
	if (!IsValid(BaseCamera) || !BaseCamera->HasValidTarget()) return false;
	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	FocusCamera = GetWorld()->SpawnActor<AGKitTargetCameraActor>(BaseCamera->GetClass(), BaseCamera->GetActorTransform(), Params);
	if (!IsValid(FocusCamera)) return false;
	FocusCamera->CopyRuntimeCameraSetupFrom(BaseCamera);
	if (bActorTarget) FocusCamera->SetTarget(TargetActor, true);
	else FocusCamera->SetOrbitPivotLocation(*WorldLocation);
	if (ZoomDistance >= 0.0f) FocusCamera->SetZoomDistance(ZoomDistance);
	if (!FocusCamera->HasValidTarget())
	{
		FocusCamera->Destroy(); FocusCamera = nullptr; return false;
	}
	FocusViewTarget = TargetActor;
	ActiveFocusHandle = FGuid::NewGuid();
	OutGuid = ActiveFocusHandle;
	FocusPolicyOwner = FGuid::NewGuid();
	FocusPresentationPolicy = Policy;
	if (bActorTarget) TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	ApplyPresentationPolicy(FocusPolicyOwner, Policy.bBlockGameplayInput, Policy.bBlockUIInput, Policy.bHideGameplayHUD);
	if (ApplyCameraViewRequest(&Transition)) return true;
	ReleaseTemporaryCameraTarget(false);
	OutGuid.Invalidate();
	return false;
}

bool UGKitCameraDirectorComponent::RestoreCameraTarget(const FGuid TemporaryCameraGuid, const FViewTargetTransitionParams& Transition)
{
	if (!TemporaryCameraGuid.IsValid() || TemporaryCameraGuid != ActiveFocusHandle) return false;
	ReleaseTemporaryCameraTarget(true);
	if (ApplyCameraViewRequest(&Transition)) return true;
	CleanupRetiringFocusCamera();
	bFocusHandoffPending = false;
	ClearPresentationPolicy(FocusPolicyOwner, FocusPresentationPolicy.bHideGameplayHUD);
	FocusPolicyOwner.Invalidate();
	FocusPresentationPolicy = FGKitTemporaryCameraPolicy();
	return false;
}

void UGKitCameraDirectorComponent::ReleaseTemporaryCameraTarget(const bool bHoldPolicyUntilHandoff)
{
	if (IsValid(FocusCamera)) RetiringFocusCamera = FocusCamera;
	FocusCamera = nullptr;
	if (AActor* Target = FocusViewTarget.Get()) Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	FocusViewTarget.Reset();
	ActiveFocusHandle.Invalidate();
	bFocusHandoffPending = bHoldPolicyUntilHandoff;
	if (!bHoldPolicyUntilHandoff)
	{
		CleanupRetiringFocusCamera();
		ClearPresentationPolicy(FocusPolicyOwner, FocusPresentationPolicy.bHideGameplayHUD);
		FocusPolicyOwner.Invalidate();
		FocusPresentationPolicy = FGKitTemporaryCameraPolicy();
	}
}

void UGKitCameraDirectorComponent::ApplyPresentationPolicy(const FGuid& Owner, const bool bBlockGameplayInput, const bool bBlockUIInput, const bool bHideHUD)
{
	if (UGKitInputRouterComponent* Router = InputRouter.Get()) Router->SetCameraInputBlocked(Owner, bBlockGameplayInput);
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(Owner, bBlockUIInput);
		if (bHideHUD)
		{
			if (UGKitUIRootWidget* Root = Flow->GetActiveUIRoot())
			{
				Root->SetGameplayHUDVisible(false);
				bOwnsHiddenGameplayHUD = true;
			}
		}
	}
}

void UGKitCameraDirectorComponent::ClearPresentationPolicy(const FGuid& Owner, const bool bHideHUD)
{
	if (UGKitInputRouterComponent* Router = InputRouter.Get()) Router->ClearCameraInputPolicy(Owner);
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(Owner, false);
		if (bHideHUD && bOwnsHiddenGameplayHUD)
		{
			if (UGKitUIRootWidget* Root = Flow->GetActiveUIRoot()) Root->SetGameplayHUDVisible(true);
			bOwnsHiddenGameplayHUD = false;
		}
	}
}

bool UGKitCameraDirectorComponent::PlayCinematic(ALevelSequenceActor* SequenceActor, const FGKitCinematicInputPolicy& InputPolicy)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller || !IsValid(SequenceActor) || SequenceActor->GetWorld() != GetWorld() || bCinematicActive || bCinematicHandoffPending) return false;
	ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer();
	AGKitPlayerCameraManager* Manager = ResolveCameraManager();
	if (!Player || !Manager || Player->IsPlaying() || Player->IsPaused()) return false;
	ActiveCinematicActor = SequenceActor;
	ActiveCinematicPlayer = Player;
	SequenceActor->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleCinematicActorDestroyed);
	Player->OnStop.AddUniqueDynamic(this, &ThisClass::HandleCinematicStopped);
	Player->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleCinematicFinished);
	CinematicPolicy = InputPolicy;
	CinematicPolicyOwner = FGuid::NewGuid();
	bCinematicActive = true;
	bCinematicEndAwaitingHandoff = false;
	PendingCinematicEndReason = EGKitCinematicEndReason::Interrupted;
	++CameraRequestRevision;
	Manager->BeginExternalCameraControl(CameraRequestRevision);
	if (UGKitInputRouterComponent* Router = InputRouter.Get())
	{
		Router->SetCinematicInputEnabled(InputPolicy.bSkippable, InputPolicy.bBlockGameplayInput);
	}
	ApplyPresentationPolicy(CinematicPolicyOwner, InputPolicy.bBlockGameplayInput, InputPolicy.bBlockUIInput, InputPolicy.bHideGameplayHUD);
	Player->Play();
	if (!Player->IsPlaying())
	{
		HandleCinematicStopped();
		return false;
	}
	return true;
}

bool UGKitCameraDirectorComponent::StopCinematic()
{
	UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get();
	if (!bCinematicActive || !Player) return false;
	PendingCinematicEndReason = EGKitCinematicEndReason::Cancelled;
	if (Player->IsPlaying() || Player->IsPaused()) Player->Stop();
	else HandleCinematicStopped();
	return true;
}

bool UGKitCameraDirectorComponent::SkipCinematic()
{
	UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get();
	if (!bCinematicActive || !CinematicPolicy.bSkippable || bCinematicHandoffPending || !Player
		|| (!Player->IsPlaying() && !Player->IsPaused())) return false;
	PendingCinematicEndReason = EGKitCinematicEndReason::Skipped;
	Player->GoToEndAndStop();
	return true;
}

void UGKitCameraDirectorComponent::HandleCinematicFinished()
{
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get())
	{
		if (Player->IsPlaying()) return;
		if (Player->IsPaused()) return; // PauseAtEnd retains Sequencer ownership until Stop/Skip.
	}
	PendingCinematicEndReason = EGKitCinematicEndReason::Finished;
	HandleCinematicStopped();
}

void UGKitCameraDirectorComponent::HandleCinematicStopped()
{
	if (!bCinematicActive || bCinematicHandoffPending) return;
	bCinematicActive = false;
	bCinematicHandoffPending = true;
	bCinematicEndAwaitingHandoff = true;
	if (UGKitInputRouterComponent* Router = InputRouter.Get()) Router->SetCinematicInputEnabled(false);
	if (UGKitInputRouterComponent* Router = InputRouter.Get())
	{
		HandoffPolicyOwner = FGuid::NewGuid();
		Router->SetCameraInputBlocked(HandoffPolicyOwner, CinematicPolicy.bBlockGameplayInput);
	}
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(CinematicPolicyOwner, false);
		if (CinematicPolicy.bBlockUIInput)
		{
			Flow->SetTemporaryInputSuppressed(HandoffPolicyOwner, true);
		}
	}
	AppliedViewTarget.Reset();
	AppliedCameraComponent.Reset();
	if (!ApplyCameraViewRequest()) FinishCinematicHandoff(false);
}

void UGKitCameraDirectorComponent::HandleCinematicActorDestroyed(AActor*)
{
	PendingCinematicEndReason = EGKitCinematicEndReason::Interrupted;
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get(); Player && (Player->IsPlaying() || Player->IsPaused())) Player->Stop();
	else HandleCinematicStopped();
}

void UGKitCameraDirectorComponent::FinishCinematicHandoff(const bool bCameraReady)
{
	if (!bCinematicHandoffPending) return;
	bCinematicHandoffPending = false;
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get())
	{
		Player->OnStop.RemoveDynamic(this, &ThisClass::HandleCinematicStopped);
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleCinematicFinished);
	}
	if (ALevelSequenceActor* Actor = ActiveCinematicActor.Get()) Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleCinematicActorDestroyed);
	ActiveCinematicPlayer.Reset();
	ActiveCinematicActor.Reset();
	ClearPresentationPolicy(CinematicPolicyOwner, CinematicPolicy.bHideGameplayHUD);
	ClearPresentationPolicy(HandoffPolicyOwner, false);
	CinematicPolicyOwner.Invalidate();
	HandoffPolicyOwner.Invalidate();
	if (bCinematicEndAwaitingHandoff)
	{
		bCinematicEndAwaitingHandoff = false;
		OnCinematicEnded.Broadcast(bCameraReady ? PendingCinematicEndReason : EGKitCinematicEndReason::Interrupted);
	}
}

void UGKitCameraDirectorComponent::CleanupRetiringFocusCamera()
{
	if (IsValid(RetiringFocusCamera)) RetiringFocusCamera->Destroy();
	RetiringFocusCamera = nullptr;
}

void UGKitCameraDirectorComponent::SyncEnhancedInputBindings()
{
	APlayerController* Controller = GetOwningLocalController();
	UEnhancedInputComponent* EnhancedInput = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	UGKitInputProfile* Profile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	UInputAction* LookAction = Profile ? Profile->LookAction.LoadSynchronous() : nullptr;
	UInputAction* SkipAction = Profile ? Profile->CinematicSkipAction.LoadSynchronous() : nullptr;
	if (EnhancedInput == BoundInputComponent.Get() && LookAction == BoundLookAction.Get() && SkipAction == BoundCinematicSkipAction.Get()) return;
	RemoveEnhancedInputBindings();
	if (!EnhancedInput) return;
	BoundInputComponent = EnhancedInput;
	if (LookAction)
	{
		const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ThisClass::HandleLookAction);
		LookBindingHandle = Binding.GetHandle(); bHasLookBinding = true; BoundLookAction = LookAction;
	}
	if (SkipAction)
	{
		const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(SkipAction, ETriggerEvent::Started, this, &ThisClass::HandleCinematicSkipAction);
		CinematicSkipBindingHandle = Binding.GetHandle(); bHasCinematicSkipBinding = true; BoundCinematicSkipAction = SkipAction;
	}
}

void UGKitCameraDirectorComponent::RemoveEnhancedInputBindings()
{
	if (UEnhancedInputComponent* Input = BoundInputComponent.Get())
	{
		if (bHasLookBinding) Input->RemoveBindingByHandle(LookBindingHandle);
		if (bHasZoomBinding) Input->RemoveBindingByHandle(ZoomBindingHandle);
		if (bHasCinematicSkipBinding) Input->RemoveBindingByHandle(CinematicSkipBindingHandle);
	}
	BoundInputComponent.Reset(); BoundLookAction.Reset(); BoundZoomAction.Reset(); BoundCinematicSkipAction.Reset();
	LookBindingHandle = ZoomBindingHandle = CinematicSkipBindingHandle = 0;
	bHasLookBinding = bHasZoomBinding = bHasCinematicSkipBinding = false;
}

void UGKitCameraDirectorComponent::HandlePossessedPawnChanged(APawn*, APawn* NewPawn)
{
	FollowPawn = NewPawn;
	const bool bWasPawnCamera = CameraViewMode == EGKitCameraMode::Scene && bSceneCameraFromPossessedPawn;
	if (IsValid(NewPawn) && bAutoSelectCameraOnPossess
		&& (CameraViewMode == EGKitCameraMode::Follow || CameraViewMode == EGKitCameraMode::None || bWasPawnCamera))
	{
		SelectStartupCamera(NewPawn);
	}
	else if ((CameraViewMode == EGKitCameraMode::Follow || bWasPawnCamera) && !IsValid(NewPawn))
	{
		if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset();
		SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		ApplyCameraViewRequest();
	}
	else if (CameraViewMode == EGKitCameraMode::Follow && IsValid(NewPawn))
	{
		if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset();
		SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		ApplyCameraViewRequest();
	}
}

void UGKitCameraDirectorComponent::SelectStartupCamera(APawn* Pawn)
{
	if (!IsValid(Pawn))
	{
		return;
	}

	if (UGKitPawnCameraSourceComponent* CameraSource = Pawn->FindComponentByClass<UGKitPawnCameraSourceComponent>())
	{
		if (UCameraComponent* Camera = CameraSource->GetCameraComponent())
		{
			if (SetSceneCamera(Camera))
			{
				return;
			}
		}
	}

	FollowActor(Pawn, ResolveCameraManager() ? ResolveCameraManager()->DefaultViewTransition : FViewTargetTransitionParams());
}

void UGKitCameraDirectorComponent::HandleWorldReadinessRequested(UWorld* World)
{
	UGKitApplicationSubsystem* Application = ApplicationSubsystem.Get();
	if (!bRequireCameraForGameplayReadiness || !IsValid(World) || World != GetWorld()
		|| !Application || Application->GetCurrentWorldRole() != EGKitWorldRole::Gameplay)
	{
		return;
	}
	bCameraReadinessRequested = true;
	CameraReadinessWorld = World;
	Application->SetReadinessBlocker(World, TEXT("GKit.CameraView"), !IsCameraReady());
}

void UGKitCameraDirectorComponent::HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (Actor == FocusViewTarget.Get())
	{
		if (ActiveFocusHandle.IsValid()) RestoreCameraTarget(ActiveFocusHandle, ResolveCameraManager() ? ResolveCameraManager()->DefaultViewTransition : FViewTargetTransitionParams());
		return;
	}
	if (Actor == CameraViewTarget.Get())
	{
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset(); SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		ApplyCameraViewRequest();
	}
}

void UGKitCameraDirectorComponent::HandleLookAction(const FInputActionValue& Value)
{
	if (Value.GetValueType() == EInputActionValueType::Axis2D) AddOrbitInput(Value.Get<FVector2D>());
}

void UGKitCameraDirectorComponent::HandleZoomAction(const FInputActionValue& Value)
{
	AddCameraZoomInput(Value.Get<float>());
}

void UGKitCameraDirectorComponent::HandleCinematicSkipAction(const FInputActionValue&)
{
	SkipCinematic();
}
