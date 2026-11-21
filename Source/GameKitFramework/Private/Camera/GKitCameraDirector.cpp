#include "Camera/GKitCameraDirector.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/GKitCameraRigActor.h"
#include "Camera/GKitCameraConfiguration.h"
#include "Camera/GKitCameraSyncComponent.h"
#include "Camera/GKitPawnCameraSourceComponent.h"
#include "Camera/GKitTargetCameraActor.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Application/Composition/GKitApplicationSubsystem.h"
#include "CommonInputSubsystem.h"
#include "Containers/Ticker.h"
#include "EnhancedInputComponent.h"
#include "Engine/Engine.h"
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
#include "Math/RotationMatrix.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraDirectorManager, Log, All);

namespace
{
	UGKitCameraOperatorComponent* GetCameraOperator(AActor* Actor, const bool bLogAmbiguity = false)
	{
		if (!IsValid(Actor)) return nullptr;
		TArray<UGKitCameraOperatorComponent*> Operators;
		Actor->GetComponents<UGKitCameraOperatorComponent>(Operators);
		if (Operators.Num() != 1)
		{
			if (bLogAmbiguity && Operators.Num() > 1)
				UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Camera source %s has %d Camera Operators; source selection is ambiguous."), *GetNameSafe(Actor), Operators.Num());
			return nullptr;
		}
		return IsValid(Operators[0]) && Operators[0]->ResolveReferences() ? Operators[0] : nullptr;
	}

	bool IsUsableCameraActor(const AActor* Actor, const TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UCameraComponent>>& RegisteredSources)
	{
		if (!IsValid(Actor)) return false;
		if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(const_cast<AActor*>(Actor)))
		{
			return IsValid(Operator) && IsValid(Operator->GetCamera());
		}
		if (const AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(Actor))
		{
			return TargetRig->HasValidTarget() && IsValid(TargetRig->GetAuthoredCameraComponent());
		}
		if (const TWeakObjectPtr<UCameraComponent>* Camera = RegisteredSources.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Actor))))
		{
			return !IsValid(Camera->Get()) || Camera->Get()->GetOwner() == Actor;
		}
		return true;
	}

	bool IsCameraSourceTrackingPawn(AActor* Source, const APawn* Pawn)
	{
		if (!IsValid(Source) || !IsValid(Pawn)) return false;
		if (Source == Pawn) return true;
		if (const AGKitTargetCameraActor* LegacyRig = Cast<AGKitTargetCameraActor>(Source);
			LegacyRig && LegacyRig->GetTarget() == Pawn) return true;
		if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(Source))
		{
			const UGKitCameraTrackingComponent* Anchor = Operator->GetCameraAnchor();
			return IsValid(Anchor) && (Anchor->TargetActor == Pawn
				|| (IsValid(Anchor->TargetComponent) && Anchor->TargetComponent->GetOwner() == Pawn));
		}
		return false;
	}
}


AGKitCameraDirector::AGKitCameraDirector(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FViewTargetTransitionParams AGKitCameraDirector::GetDefaultViewTransition() const
{
	FViewTargetTransitionParams Result;
	Result.BlendTime = DefaultBlendTime;
	Result.BlendFunction = DefaultBlendFunction;
	Result.BlendExp = DefaultBlendExponent;
	Result.bLockOutgoing = bDefaultLockOutgoing;
	return Result;
}

void AGKitCameraDirector::ApplyViewTarget(AActor* Source, const int64 Revision, const FViewTargetTransitionParams& Transition)
{
	if (IsValid(Source) && !IsCameraSourceRegistered(Source)) RegisterCameraSource(Source);
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	bExternalCameraControl = false;
	ExpectedViewTarget = IsValid(Source) ? Source : nullptr;
	if (!IsValid(Source)) return;
	FViewTargetTransitionParams EffectiveTransition = Transition;
	if (!bHasValidPOV) EffectiveTransition.BlendTime = 0.0f;
	SetViewTarget(Source, EffectiveTransition);
	// Native SetViewTarget can cancel an in-flight blend when returning to its current
	// ViewTarget. In that path UE clears PendingViewTarget but leaves BlendTimeToGo stale.
	if (ViewTarget.Target == Source && !PendingViewTarget.Target)
	{
		BlendTimeToGo = 0.0f;
	}
}

bool AGKitCameraDirector::RegisterCameraSource(AActor* SourceActor, UCameraComponent* CameraComponent)
{
	if (!IsValid(SourceActor) || SourceActor->GetWorld() != GetWorld()
		|| (CameraComponent && (!IsValid(CameraComponent) || CameraComponent->GetOwner() != SourceActor || CameraComponent->GetWorld() != GetWorld()))) return false;
	const TWeakObjectPtr<AActor> Key(SourceActor);
	const bool bWasRegistered = RegisteredCameraSources.Contains(Key);
	RegisteredCameraSources.Add(Key, IsValid(CameraComponent) ? CameraComponent : nullptr);
	if (!bWasRegistered) SourceActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	return true;
}

bool AGKitCameraDirector::UnregisterCameraSource(AActor* SourceActor)
{
	if (!IsValid(SourceActor) || SourceActor == GetViewTarget() || SourceActor == PendingViewTarget.Target) return false;
	SourceActor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	return RegisteredCameraSources.Remove(TWeakObjectPtr<AActor>(SourceActor)) > 0;
}

bool AGKitCameraDirector::IsCameraSourceRegistered(AActor* SourceActor) const
{
	return IsValid(SourceActor) && RegisteredCameraSources.Contains(TWeakObjectPtr<AActor>(SourceActor));
}

void AGKitCameraDirector::BeginExternalCameraControl(const int64 Revision)
{
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	ExpectedViewTarget.Reset();
	bExternalCameraControl = true;
}

void AGKitCameraDirector::InvalidateViewTarget(const int64 Revision)
{
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	ExpectedViewTarget.Reset();
	bExternalCameraControl = false;
}

bool AGKitCameraDirector::IsCameraViewReady(const int64 Revision) const
{
	if (Revision != ExpectedRevision || EvaluatedRevision != Revision || !bHasValidPOV || !IsValid(GetViewTarget())) return false;
	if (bExternalCameraControl) return true;
	const AActor* Expected = ExpectedViewTarget.Get();
	return IsValid(Expected) && (GetViewTarget() == Expected || PendingViewTarget.Target == Expected);
}

bool AGKitCameraDirector::IsCameraRevisionTransitionComplete(const int64 Revision) const
{
	return IsCameraViewReady(Revision) && BlendTimeToGo <= 0.f && !PendingViewTarget.Target
		&& (bExternalCameraControl || ViewTarget.Target == ExpectedViewTarget.Get());
}

FString AGKitCameraDirector::GetReadinessDiagnostic(const int64 Revision) const
{
	const FMinimalViewInfo& POV = GetCameraCacheView();
	return FString::Printf(TEXT("revision=%lld expectedRevision=%lld evaluatedRevision=%lld validPOV=%d external=%d expected=%s current=%s pending=%s blendRemaining=%.3f POV=(%s FOV=%.2f)"),
		static_cast<long long>(Revision), static_cast<long long>(ExpectedRevision), static_cast<long long>(EvaluatedRevision), bHasValidPOV,
		bExternalCameraControl, *GetNameSafe(ExpectedViewTarget.Get()), *GetNameSafe(ViewTarget.Target), *GetNameSafe(PendingViewTarget.Target),
		BlendTimeToGo, *POV.Location.ToCompactString(), POV.FOV);
}

void AGKitCameraDirector::DoUpdateCamera(const float DeltaTime)
{
	ReconcilePendingPossessionChange();
	UpdateCameraRuntime(DeltaTime);
	PrepareCameraActor(ViewTarget.Target, DeltaTime);
	if (PendingViewTarget.Target != ViewTarget.Target) PrepareCameraActor(PendingViewTarget.Target, DeltaTime);
	SynchronizeControlRotationFromOperator(GetCameraOperator(GetActiveCameraSource()));
	Super::DoUpdateCamera(DeltaTime);
	const FMinimalViewInfo& POV = GetCameraCacheView();
	bHasValidPOV = !POV.Location.ContainsNaN() && !POV.Rotation.ContainsNaN() && FMath::IsFinite(POV.FOV)
		&& IsUsableCameraActor(bExternalCameraControl ? GetViewTarget() : ExpectedViewTarget.Get(), RegisteredCameraSources);
	EvaluatedRevision = bHasValidPOV ? ExpectedRevision : INDEX_NONE;
	RefreshActiveCameraEvents(bExternalCameraControl ? nullptr : ActiveContext.Get());
}

void AGKitCameraDirector::ApplyControlRotationSync(const EGKitCameraControlRotationSyncPolicy Policy,
	const FRotator& LogicalLookRotation)
{
	if (Policy != EGKitCameraControlRotationSyncPolicy::CameraLook || bExternalCameraControl
		|| bCinematicActive || bCinematicHandoffPending || LogicalLookRotation.ContainsNaN())
	{
		return;
	}

	APlayerController* Controller = GetOwningLocalController();
	if (!IsValid(Controller)) return;

	if (Controller->GetControlRotation().Equals(LogicalLookRotation, 0.01f)) return;
	Controller->SetControlRotation(LogicalLookRotation);
}

void AGKitCameraDirector::SynchronizeControlRotationFromOperator(const UGKitCameraOperatorComponent* Operator)
{
	if (!IsValid(Operator)) return;
	// GetViewRotation is the rig's logical look direction, before the native ViewTarget blend.
	ApplyControlRotationSync(Operator->GetControlRotationSyncPolicy(), Operator->GetViewRotation());
}

void AGKitCameraDirector::PrepareCameraActor(AActor* Actor, const float DeltaTime)
{
	if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(Actor)) Operator->Evaluate(DeltaTime);
	if (AGKitCameraRigActor* Rig = Cast<AGKitCameraRigActor>(Actor)) Rig->PrepareCameraSource(DeltaTime);
	else if (AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(Actor))
	{
		if (!GetCameraOperator(Actor)) TargetRig->PrepareCameraSource(DeltaTime);
		TargetRig->UpdateCameraSource(DeltaTime);
	}
}

void AGKitCameraDirector::UpdateViewTarget(FTViewTarget& OutVT, const float DeltaTime)
{
	if (IsValid(OutVT.Target))
	{
		if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredCameraSources.Find(TWeakObjectPtr<AActor>(OutVT.Target)))
		{
			if (UCameraComponent* Camera = Registered->Get(); IsValid(Camera) && Camera->GetOwner() == OutVT.Target)
			{
				Camera->GetCameraView(DeltaTime, OutVT.POV);
				return;
			}
		}
		if (const AGKitCameraRigActor* Rig = Cast<AGKitCameraRigActor>(OutVT.Target))
		{
			if (const UGKitCameraOperatorComponent* Operator = Rig->GetCameraOperator())
			{
				if (UCameraComponent* Camera = Operator->GetCamera()) { Camera->GetCameraView(DeltaTime, OutVT.POV); return; }
			}
		}
		if (const AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(OutVT.Target))
		{
			if (UCameraComponent* Camera = TargetRig->GetAuthoredCameraComponent()) { Camera->GetCameraView(DeltaTime, OutVT.POV); return; }
		}
	}
	Super::UpdateViewTarget(OutVT, DeltaTime);
}

void AGKitCameraDirector::HandleCameraSourceEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(Actor)) Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	RegisteredCameraSources.Remove(TWeakObjectPtr<AActor>(Actor));
	for (auto It = SpawnedContextRigs.CreateIterator(); It; ++It)
	{
		if (It.Value().Rig.Get() == Actor) It.RemoveCurrent();
	}
	HandleTargetEndPlay(Actor, EndPlayReason);
}

void AGKitCameraDirector::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller)
	{
		return;
	}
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
	BindPossessedPawnRestart(FollowPawn.Get());
	SyncCameraSync(FollowPawn.Get());
	SyncEnhancedInputBindings();
	if (IsValid(FollowPawn.Get()) && CameraViewMode == EGKitCameraMode::None)
	{
		SelectStartupCamera(FollowPawn.Get());
	}
}

void AGKitCameraDirector::InitializeFor(APlayerController* PC)
{
	Super::InitializeFor(PC);
	if (IsValid(PC) && PC->IsLocalController())
	{
		if (PC->bAutoManageActiveCameraTarget && !bWarnedAutoManageActiveCameraTarget)
		{
			const FString Warning = FString::Printf(
				TEXT("GKit Camera Director: Auto Manage Active Camera Target is enabled on %s. UE may change ViewTarget during Possess (usually to the Pawn); set it false to let GKit own camera selection."),
				*GetNameSafe(PC));
			UE_LOG(LogGKitCameraDirectorManager, Warning, TEXT("%s"), *Warning);
#if UE_BUILD_DEVELOPMENT
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 10.0f, FColor::Yellow, Warning);
			}
#endif
			bWarnedAutoManageActiveCameraTarget = true;
		}
		FollowPawn = PC->GetPawn();
		SyncCameraSync(FollowPawn.Get());
	}
}

void AGKitCameraDirector::UpdateCameraRuntime(const float DeltaTime)
{
	if (!GetOwningLocalController()) return;
	SyncEnhancedInputBindings();
	PruneSpawnedContextRigCache();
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
		if (CameraViewMode == EGKitCameraMode::None)
		{
			FinishCinematicHandoff(false);
		}
		else if (IsCameraRevisionTransitionComplete(CameraRequestRevision))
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
	if (RetiringCustomRigCameras.Num() > 0
		&& !bCinematicActive && !bCinematicHandoffPending
		&& !IsExternalCameraControlActive()
		&& (CameraViewMode == EGKitCameraMode::None || IsCameraTransitionComplete()))
	{
		for (AGKitTargetCameraActor* RetiringCamera : RetiringCustomRigCameras)
		{
			if (IsValid(RetiringCamera) && RetiringCamera != ThirdPersonCamera && RetiringCamera != CustomRigCamera)
			{
				RetiringCamera->Destroy();
			}
		}
		RetiringCustomRigCameras.Reset();
	}
	if (RetiringContextRigs.Num() > 0 && !bCinematicActive && !bCinematicHandoffPending
		&& !IsExternalCameraControlActive()
		&& (CameraViewMode == EGKitCameraMode::None || IsCameraTransitionComplete()))
	{
		for (AActor* RetiringRig : RetiringContextRigs)
		{
			if (IsValid(RetiringRig) && RetiringRig != GetActiveCameraSource()
				&& RetiringRig->GetOwner() == GetOwningLocalController()) RetiringRig->Destroy();
		}
		RetiringContextRigs.Reset();
	}
}

void AGKitCameraDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearPendingPossessionReconciliation();
	RemoveEnhancedInputBindings();
	if (APlayerController* Controller = GetOwningLocalController())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	AActor* BaseOwnedSourceForCleanup = BaseCameraOwnedSource.Get();
	BindPossessedPawnRestart(nullptr);
	SyncCameraSync(nullptr);
	ClearBaseCamera();
	if (AActor* Target = CameraViewTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	if (AActor* Target = FocusViewTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	if (AActor* Source = AppliedViewTarget.Get())
	{
		Source->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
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
	const TArray<AGKitTargetCameraActor*> OwnedCameras = {
		FollowCamera.Get(), RuntimeOrbitCamera.Get(), FocusCamera.Get(), RetiringFocusCamera.Get(), CustomRigCamera.Get(), ThirdPersonCamera.Get()
	};
	for (AGKitTargetCameraActor* Camera : OwnedCameras)
	{
		if (IsValid(Camera) && Camera->GetOwner() == GetOwningLocalController())
		{
			Camera->Destroy();
		}
	}
	for (AGKitTargetCameraActor* Camera : RetiringCustomRigCameras)
	{
		if (IsValid(Camera) && Camera->GetOwner() == GetOwningLocalController()) Camera->Destroy();
	}
	for (AActor* Rig : RetiringContextRigs)
	{
		if (IsValid(Rig) && Rig->GetOwner() == GetOwningLocalController()) Rig->Destroy();
	}
	TArray<TWeakObjectPtr<AActor>> SpawnedRigsToDestroy;
	for (const TPair<FString, FGKitSpawnedContextRigCacheEntry>& Entry : SpawnedContextRigs)
	{
		SpawnedRigsToDestroy.Add(Entry.Value.Rig);
	}
	for (const TWeakObjectPtr<AActor>& RigRef : SpawnedRigsToDestroy)
	{
		if (AActor* Rig = RigRef.Get(); IsValid(Rig) && Rig->GetOwner() == GetOwningLocalController()) Rig->Destroy();
	}
	if (AActor* BaseSource = BaseOwnedSourceForCleanup; IsValid(BaseSource)
		&& BaseSource->GetOwner() == GetOwningLocalController()
		&& (!Cast<AGKitTargetCameraActor>(BaseSource)
			|| !OwnedCameras.Contains(Cast<AGKitTargetCameraActor>(BaseSource)))
		&& !SpawnedRigsToDestroy.Contains(TWeakObjectPtr<AActor>(BaseSource))
		&& !RetiringContextRigs.Contains(BaseSource)
		&& !RetiringCustomRigCameras.Contains(Cast<AGKitTargetCameraActor>(BaseSource)))
	{
		BaseSource->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

APlayerController* AGKitCameraDirector::GetOwningLocalController() const
{
	APlayerController* Controller = PCOwner;
	return Controller && Controller->IsLocalController() ? Controller : nullptr;
}

bool AGKitCameraDirector::ApplyCameraViewRequest(const FViewTargetTransitionParams* TransitionOverride)
{
	AGKitCameraDirector* Manager = this;
	if (!Manager)
	{
		UE_LOG(LogGKitCameraDirectorManager, Warning, TEXT("Camera request rejected: local PlayerController is not using AGKitCameraDirector."));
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
		case EGKitCameraMode::CustomRig:
			EffectiveTarget = IsValid(CustomRigCamera) ? CustomRigCamera.Get() : ActiveContextSource.Get();
			break;
		case EGKitCameraMode::ThirdPerson:
			EffectiveTarget = ThirdPersonCamera;
			break;
		default:
			EffectiveTarget = CameraViewTarget.Get();
			break;
		}
	}

	if (!IsValid(EffectiveTarget))
	{
		++CameraRequestRevision;
		if (AActor* PreviousSource = AppliedViewTarget.Get())
		{
			PreviousSource->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
		}
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		Manager->InvalidateViewTarget(CameraRequestRevision);
		OnActiveCameraComponentChanged.Broadcast(nullptr);
		RefreshActiveCameraEvents(ActiveContext.Get());
		return false;
	}
	UCameraComponent* ExplicitCameraComponent = nullptr;
	if (CameraViewMode == EGKitCameraMode::Scene && IsValid(SceneCameraSource.Get())
		&& SceneCameraSource->GetOwner() == EffectiveTarget)
	{
		ExplicitCameraComponent = SceneCameraSource.Get();
	}
	else if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(EffectiveTarget))
	{
		ExplicitCameraComponent = Operator->GetCamera();
	}
	else if (const AGKitTargetCameraActor* CameraRig = Cast<AGKitTargetCameraActor>(EffectiveTarget))
	{
		ExplicitCameraComponent = CameraRig->GetAuthoredCameraComponent();
	}
	if (!Manager->RegisterCameraSource(EffectiveTarget, ExplicitCameraComponent))
	{
		return false;
	}
	if (AppliedViewTarget.Get() == EffectiveTarget && AppliedCameraComponent.Get() == ExplicitCameraComponent)
	{
		BroadcastCameraControlPolicy();
		RefreshActiveCameraEvents(ActiveContext.Get());
		return true;
	}
	if (AActor* PreviousSource = AppliedViewTarget.Get(); IsValid(PreviousSource) && PreviousSource != EffectiveTarget)
	{
		PreviousSource->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	EffectiveTarget->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);

	++CameraRequestRevision;
	AppliedViewTarget = EffectiveTarget;
	AppliedCameraComponent = ExplicitCameraComponent;
	const FViewTargetTransitionParams& Transition = TransitionOverride
		? *TransitionOverride
		: Manager->GetDefaultViewTransition();
	Manager->ApplyViewTarget(EffectiveTarget, CameraRequestRevision, Transition);
	OnActiveCameraComponentChanged.Broadcast(GetActiveCameraComponent());
	RefreshActiveCameraEvents(ActiveContext.Get());
	BroadcastCameraControlPolicy();
	return true;
}

bool AGKitCameraDirector::SetSceneCamera(UCameraComponent* Camera)
{
	AGKitCameraDirector* Manager = this;
	return SetSceneCameraWithTransition(Camera, Manager ? Manager->GetDefaultViewTransition() : FViewTargetTransitionParams());
}

bool AGKitCameraDirector::SetSceneCameraWithTransition(UCameraComponent* Camera, const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	AActor* CameraOwner = IsValid(Camera) ? Camera->GetOwner() : nullptr;
	if (!Controller || !IsValid(CameraOwner) || Camera->GetWorld() != GetWorld() || CameraOwner->GetWorld() != GetWorld())
	{
		return false;
	}
	RetireCustomRigIfReplaced(CameraOwner);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::Scene;
	CameraViewTarget = CameraOwner;
	ActiveContextSource.Reset();
	SceneCameraSource = Camera;
	ActiveContext = nullptr;
	const APawn* CameraPawn = Cast<APawn>(CameraOwner);
	bSceneCameraFromPossessedPawn = CameraPawn && CameraPawn == Controller->GetPawn();
	if (bSceneCameraFromPossessedPawn && Camera->bUsePawnControlRotation)
	{
		CameraControlPolicy = EGKitCameraControlPolicy::CameraFacing;
		bCameraControlPolicyActive = true;
	}
	else
	{
		bCameraControlPolicyActive = false;
	}
	CameraOwner->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::EnsureFollowCamera(AActor* TargetActor, const bool bUseActiveContext)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller || !IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()) return false;
	if (!IsValid(FollowCamera))
	{
		UClass* CameraClass = AGKitTargetCameraActor::StaticClass();
		bool bAmbiguous = false;
		if (bUseActiveContext)
		{
			if (UGKitCameraContextDefinition* Definition = FindContext(ActiveContext.Get(), bAmbiguous); Definition && !bAmbiguous)
			{
				const bool bContextCreatesRig = Definition->RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew
					|| (Definition->RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback
						&& Definition->Fallback == EGKitCameraFallbackPolicy::CreateNewRig);
				if (bContextCreatesRig && Definition->DefaultRigClass
					&& Definition->DefaultRigClass->IsChildOf(AGKitTargetCameraActor::StaticClass()))
				{
					CameraClass = Definition->DefaultRigClass.Get();
				}

				bool bPawnOverrideAmbiguous = false;
				if (const FGKitPawnCameraContextOverride* PawnOverride = FindPawnContextOverride(Definition, bPawnOverrideAmbiguous);
					PawnOverride && !bPawnOverrideAmbiguous && PawnOverride->RigClassOverride
					&& PawnOverride->RigClassOverride->IsChildOf(AGKitTargetCameraActor::StaticClass()))
				{
					CameraClass = PawnOverride->RigClassOverride.Get();
				}
			}
		}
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

void AGKitCameraDirector::RetireCustomRigIfReplaced(AActor* NewSource)
{
	if (IsValid(CustomRigCamera) && CustomRigCamera != ThirdPersonCamera && CustomRigCamera != NewSource
		&& CustomRigCamera->GetOwner() == GetOwningLocalController())
	{
		RetiringCustomRigCameras.AddUnique(CustomRigCamera);
		CustomRigCamera = nullptr;
	}
}

bool AGKitCameraDirector::FollowActor(AActor* TargetActor, const FViewTargetTransitionParams& Transition)
{
	if (!EnsureFollowCamera(TargetActor)) return false;
	RetireCustomRigIfReplaced(FollowCamera);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::Follow;
	CameraViewTarget = TargetActor;
	ActiveContextSource.Reset();
	SceneCameraSource.Reset();
	ActiveContext = nullptr;
	bSceneCameraFromPossessedPawn = false;
	CameraControlPolicy = EGKitCameraControlPolicy::CameraFacing;
	bCameraControlPolicyActive = true;
	TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::SetOrbitCamera(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera)
{
	AGKitCameraDirector* Manager = this;
	return SetOrbitCameraWithTransition(TargetActor, AuthoredCamera,
		Manager ? Manager->GetDefaultViewTransition() : FViewTargetTransitionParams());
}

bool AGKitCameraDirector::SetOrbitCameraWithTransition(AActor* TargetActor,
	AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	const bool bHasTarget = IsValid(TargetActor) && TargetActor->GetWorld() == GetWorld();
	const bool bHasAuthoredCamera = IsValid(AuthoredCamera) && AuthoredCamera->GetWorld() == GetWorld();
	if (!Controller || (!bHasTarget && !bHasAuthoredCamera) || (bHasTarget && bHasAuthoredCamera && TargetActor == AuthoredCamera)) return false;

	AGKitTargetCameraActor* RequestedCamera = bHasAuthoredCamera ? AuthoredCamera : RuntimeOrbitCamera.Get();
	if (!IsValid(RequestedCamera))
	{
		UClass* CameraClass = AGKitTargetCameraActor::StaticClass();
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

	RetireCustomRigIfReplaced(RequestedCamera);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	OrbitCamera = RequestedCamera;
	CameraViewMode = EGKitCameraMode::Orbit;
	CameraViewTarget = bHasTarget ? TargetActor : RequestedCamera;
	ActiveContextSource.Reset();
	SceneCameraSource.Reset();
	ActiveContext = nullptr;
	bSceneCameraFromPossessedPawn = false;
	CameraControlPolicy = EGKitCameraControlPolicy::MovementOriented;
	bCameraControlPolicyActive = true;
	if (bHasTarget) TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::RequestCameraActor(AActor* CameraActor, const FViewTargetTransitionParams& Transition)
{
	if (!GetOwningLocalController() || !IsValid(CameraActor) || CameraActor->GetWorld() != GetWorld()) return false;
	if (AGKitTargetCameraActor* Rig = Cast<AGKitTargetCameraActor>(CameraActor); Rig && !Rig->HasValidTarget())
	{
		Rig->SetOrbitPivotToCurrentLocation();
		if (!Rig->HasValidTarget()) return false;
	}
	RetireCustomRigIfReplaced(CameraActor);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	UGKitCameraOperatorComponent* Operator = GetCameraOperator(CameraActor, true);
	CameraViewMode = Cast<AGKitTargetCameraActor>(CameraActor) || Operator ? EGKitCameraMode::CustomRig : EGKitCameraMode::Scene;
	CustomRigCamera = Cast<AGKitTargetCameraActor>(CameraActor);
	CameraViewTarget = CameraActor;
	ActiveContextSource = Operator ? CameraActor : nullptr;
	SceneCameraSource.Reset();
	ActiveContext = nullptr;
	bSceneCameraFromPossessedPawn = false;
	if (IsValid(Operator))
	{
		CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
		bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
	}
	else if (AGKitThirdPersonCameraActor* LegacyThirdPerson = Cast<AGKitThirdPersonCameraActor>(CameraActor))
	{
		CameraControlPolicy = LegacyThirdPerson->GetThirdPersonStance() == EGKitThirdPersonStance::Lowered
			? EGKitCameraControlPolicy::MovementOriented : EGKitCameraControlPolicy::CameraFacing;
		bCameraControlPolicyActive = true;
	}
	else
	{
		bCameraControlPolicyActive = false;
	}
	CameraActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::RequestCameraRig(TSubclassOf<AGKitTargetCameraActor> CameraRigClass,
	AActor* TargetActor, const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	UClass* RigClass = CameraRigClass.Get();
	if (!Controller || !RigClass || !RigClass->IsChildOf(AGKitTargetCameraActor::StaticClass())
		|| !IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()) return false;

	FActorSpawnParameters Params;
	Params.Owner = Controller;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGKitTargetCameraActor* NewRig = GetWorld()->SpawnActor<AGKitTargetCameraActor>(RigClass,
		TargetActor->GetActorLocation(), RigClass->GetDefaultObject<AGKitTargetCameraActor>()->GetInitialCameraRotation(), Params);
	if (!IsValid(NewRig)) return false;
	NewRig->SetTarget(TargetActor, true);
	if (!NewRig->HasValidTarget())
	{
		NewRig->Destroy();
		return false;
	}
	AGKitTargetCameraActor* PreviousRig = CustomRigCamera;
	RetireCustomRigIfReplaced(NewRig);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CustomRigCamera = NewRig;
	CameraViewMode = EGKitCameraMode::CustomRig;
	CameraViewTarget = TargetActor;
	SceneCameraSource.Reset();
	ActiveContext = nullptr;
	bSceneCameraFromPossessedPawn = false;
	if (AGKitCameraRigActor* ComposableRig = Cast<AGKitCameraRigActor>(NewRig); IsValid(ComposableRig) && IsValid(ComposableRig->GetCameraOperator()))
	{
		CameraControlPolicy = ComposableRig->GetCameraOperator()->GetRequestedPawnRotationIntent();
		bCameraControlPolicyActive = ComposableRig->GetCameraOperator()->IsRequestedControlPolicyEnabled();
	}
	else bCameraControlPolicyActive = false;
	TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	const bool bApplied = ApplyCameraViewRequest(&Transition);
	if (!bApplied)
	{
		NewRig->Destroy();
		CustomRigCamera = PreviousRig;
	}
	return bApplied;
}

UGKitCameraContextDefinition* AGKitCameraDirector::FindContext(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const
{
	bOutAmbiguous = false;
	UGKitCameraConfiguration* Configuration = CameraConfiguration.LoadSynchronous();
	return IsValid(Configuration) ? Configuration->FindContext(Context, bOutAmbiguous) : nullptr;
}

const FGKitPawnCameraContextOverride* AGKitCameraDirector::FindPawnContextOverride(
	UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const
{
	bOutAmbiguous = false;
	UGKitCameraSyncComponent* Sync = ActiveCameraSync.Get();
	if (!IsValid(Sync) || Sync->GetOwner() != FollowPawn.Get()) return nullptr;
	return Sync->FindContextOverride(Context, bOutAmbiguous);
}

void AGKitCameraDirector::SyncCameraSync(APawn* Pawn)
{
	UGKitCameraSyncComponent* PreviousSync = ActiveCameraSync.Get();
	if (IsValid(PreviousSync) && PreviousSync->GetOwner() != Pawn) PreviousSync->UnbindCameraDirector(this);
	ActiveCameraSync.Reset();
	CameraSyncPawn = Pawn;
	if (!IsValid(Pawn)) return;

	TArray<UGKitCameraSyncComponent*> Components;
	Pawn->GetComponents<UGKitCameraSyncComponent>(Components);
	if (Components.Num() == 1)
	{
		ActiveCameraSync = Components[0];
		Components[0]->BindCameraDirector(this);
	}
	else if (Components.Num() > 1)
	{
		if (IsValid(PreviousSync)) PreviousSync->UnbindCameraDirector(this);
		UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Pawn %s has %d GKit Camera Sync components; no Pawn overrides or rotation policy will be applied."),
			*GetNameSafe(Pawn), Components.Num());
	}
}

bool AGKitCameraDirector::InitializeCameraContext(UGKitCameraContextDefinition* Context,
	const FGKitCameraContextRequestParams& Params, const FViewTargetTransitionParams* TransitionOverride, AActor*& OutSource,
	UCameraComponent*& OutCamera, AActor*& OutOwnedRig)
{
	OutSource = nullptr;
	OutCamera = nullptr;
	OutOwnedRig = nullptr;
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller || !IsValid(Context)) return false;

	bool bContextAmbiguous = false;
	UGKitCameraContextDefinition* Definition = FindContext(Context, bContextAmbiguous);
	if (bContextAmbiguous)
	{
		UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Camera Configuration contains duplicate references to context asset %s."), *Context->GetPathName());
		return false;
	}
	if (Definition != Context)
	{
		UE_LOG(LogGKitCameraDirectorManager, Warning, TEXT("Camera Context asset %s is not registered in Camera Configuration."), *Context->GetPathName());
		return false;
	}

	APawn* Pawn = Controller->GetPawn();
	bool bOverrideAmbiguous = false;
	const FGKitPawnCameraContextOverride* PawnOverride = FindPawnContextOverride(Context, bOverrideAmbiguous);
	if (bOverrideAmbiguous)
	{
		UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Pawn %s has duplicate CameraSync overrides for context asset %s; no Pawn override was applied."),
			*GetNameSafe(Pawn), *Context->GetPathName());
		PawnOverride = nullptr;
	}

	TSubclassOf<AActor> RigClass = Definition->DefaultRigClass;
	FName InitialMode = Definition->InitialMode;
	if (PawnOverride)
	{
		if (PawnOverride->RigClassOverride) RigClass = PawnOverride->RigClassOverride;
		if (!PawnOverride->InitialModeOverride.IsNone()) InitialMode = PawnOverride->InitialModeOverride;
	}
	if (!Params.InitialModeOverride.IsNone()) InitialMode = Params.InitialModeOverride;

	AActor* RequestedTarget = IsValid(Params.TargetActor) ? Params.TargetActor.Get() : Pawn;
	if (IsValid(Params.TargetComponent))
	{
		if (!IsValid(RequestedTarget) || Params.TargetComponent->GetOwner() != RequestedTarget
			|| Params.TargetComponent->GetWorld() != GetWorld()) return false;
		RequestedTarget = Params.TargetComponent->GetOwner();
	}

	const bool bAlwaysCreateNew = Definition->RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew;
	const bool bUseExplicitElseFallback = Definition->RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback;
	const bool bHasExplicitSource = IsValid(Params.ExplicitSource) || IsValid(Params.ExplicitCamera);

	if (bUseExplicitElseFallback && bHasExplicitSource)
	{
		OutSource = IsValid(Params.ExplicitSource) ? Params.ExplicitSource.Get() : Params.ExplicitCamera->GetOwner();
		if (!IsValid(OutSource) || OutSource->GetWorld() != GetWorld()) return false;
		OutCamera = Params.ExplicitCamera;
		if (IsValid(OutCamera) && (OutCamera->GetOwner() != OutSource || OutCamera->GetWorld() != GetWorld())) return false;
		if (!OutCamera)
		{
			if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(OutSource)) OutCamera = Operator->GetCamera();
			else if (AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(OutSource)) OutCamera = TargetRig->GetAuthoredCameraComponent();
			else
			{
				TArray<UCameraComponent*> Cameras;
				OutSource->GetComponents<UCameraComponent>(Cameras);
				if (Cameras.Num() == 1) OutCamera = Cameras[0];
				else if (Cameras.Num() > 1) UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Explicit source %s has %d cameras; specify the camera component in the request."), *GetNameSafe(OutSource), Cameras.Num());
			}
		}
		if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(OutSource))
		{
			const FName Mode = InitialMode == TEXT("Default") ? Operator->GetDefaultModeId() : InitialMode;
			if (!Operator->SetActiveProfile(Mode, 0.0f)) return false;
		}
		else if (!InitialMode.IsNone() && InitialMode != TEXT("Default")) return false;
		return true;
	}

	const bool bPawnRigOverride = PawnOverride && PawnOverride->RigClassOverride;
	const bool bCreateRig = bAlwaysCreateNew || bPawnRigOverride
		|| (bUseExplicitElseFallback && Definition->Fallback == EGKitCameraFallbackPolicy::CreateNewRig);

	if (!bCreateRig)
	{
		if (Definition->Fallback != EGKitCameraFallbackPolicy::UseActorFallbackView || !IsValid(RequestedTarget))
		{
			UE_LOG(LogGKitCameraDirectorManager, Warning,
				TEXT("Camera Context %s has no explicit source and no valid actor fallback."), *Context->GetPathName());
			return false;
		}
		if (!InitialMode.IsNone() && InitialMode != TEXT("Default"))
		{
			UE_LOG(LogGKitCameraDirectorManager, Warning, TEXT("Actor fallback Context %s cannot apply Default Mode '%s' without a Camera Operator."),
				*Context->GetPathName(), *InitialMode.ToString());
			return false;
		}

		OutSource = RequestedTarget;
		OutCamera = nullptr;
		return true;
	}

	if (!IsValid(RequestedTarget) || !RigClass)
	{
		UE_LOG(LogGKitCameraDirectorManager, Warning, TEXT("Camera Context %s requires a valid Target Actor and Default Rig Class."),
			*Context->GetPathName());
		return false;
	}

	const FString CacheKey = FString::Printf(TEXT("%s|%s|%s"), *RigClass->GetPathName(),
		*RequestedTarget->GetPathName(), IsValid(Params.TargetComponent) ? *Params.TargetComponent->GetPathName() : TEXT("<Actor>"));
	const bool bMayReuseRig = !bAlwaysCreateNew && Definition->bReuseRig;
	AActor* Rig = nullptr;
	bool bReusedRig = false;
	if (bMayReuseRig)
	{
		if (FGKitSpawnedContextRigCacheEntry* Existing = SpawnedContextRigs.Find(CacheKey))
		{
			Rig = Existing->Rig.Get();
			if (IsValid(Rig))
			{
				bReusedRig = true;
				Existing->LastUsedSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
				Existing->IdleSinceSeconds = -1.0;
			}
			else SpawnedContextRigs.Remove(CacheKey);
		}
	}
	if (!IsValid(Rig))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = Controller;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FRotator SpawnRotation = Context->InitialCameraRotation;
		if (Context->bMatchPawnForwardOnSpawn)
		{
			if (const APawn* TargetPawn = Cast<APawn>(RequestedTarget))
			{
				const FQuat PawnYaw = FRotator(0.0f, TargetPawn->GetActorRotation().Yaw, 0.0f).Quaternion();
				SpawnRotation = (PawnYaw * Context->InitialCameraRotation.Quaternion()).Rotator();
			}
		}
		FTransform SpawnTransform(SpawnRotation, RequestedTarget->GetActorLocation());
		Rig = GetWorld()->SpawnActor<AActor>(RigClass, SpawnTransform, SpawnParams);
		if (!IsValid(Rig)) return false;
		OutOwnedRig = Rig;
	}
	UGKitCameraOperatorComponent* Operator = GetCameraOperator(Rig, true);
	const bool bWasActive = GetActiveCameraSource() == Rig || ViewTarget.Target == Rig
		|| PendingViewTarget.Target == Rig;
	if (AGKitTargetCameraActor* LegacyRig = Cast<AGKitTargetCameraActor>(Rig))
	{
		if (LegacyRig->GetTarget() != RequestedTarget || !bWasActive) LegacyRig->SetTarget(RequestedTarget, true);
		if (!LegacyRig->HasValidTarget()) return false;
	}
	else if (Operator)
	{
		UGKitCameraTrackingComponent* Anchor = Operator->GetCameraAnchor();
		const bool bAlreadyTracksSource = IsValid(Anchor)
			&& (IsValid(Params.TargetComponent)
				? Anchor->TargetComponent == Params.TargetComponent
				: Anchor->TargetActor == RequestedTarget);
		if ((!bAlreadyTracksSource || !bWasActive) && !Operator->SetTrackingSource(EGKitCameraTrackingSlot::CameraAnchor, RequestedTarget,
			Params.TargetComponent, NAME_None, RequestedTarget->GetActorLocation(), true)) return false;
	}

	if (Operator)
	{
		const FName Mode = InitialMode == TEXT("Default") ? Operator->GetDefaultModeId() : InitialMode;
		const float LocalProfileBlend = bReusedRig && bWasActive && TransitionOverride
			? FMath::Max(0.0f, TransitionOverride->BlendTime) : 0.0f;
		if (!Mode.IsNone() && !Operator->SetActiveProfile(Mode, LocalProfileBlend)) return false;
		// Prepare the first POV before this source becomes a ViewTarget. New or idle reused rigs
		// must not expose their spawn transform for a frame while tracking and the arm settle.
		Operator->Evaluate(0.0f, !bWasActive);
	}
	else if (!InitialMode.IsNone() && InitialMode != TEXT("Default")) return false;
	OutSource = Rig;
	if (IsValid(Operator)) OutCamera = Operator->GetCamera();
	else if (AGKitTargetCameraActor* LegacyRig = Cast<AGKitTargetCameraActor>(Rig)) OutCamera = LegacyRig->GetAuthoredCameraComponent();
	else
	{
		TArray<UCameraComponent*> Cameras;
		Rig->GetComponents<UCameraComponent>(Cameras);
		if (Cameras.Num() == 1) OutCamera = Cameras[0];
		else if (Cameras.Num() > 1) UE_LOG(LogGKitCameraDirectorManager, Error, TEXT("Camera source %s has no Operator and %d cameras; an explicit source camera is required."), *GetNameSafe(Rig), Cameras.Num());
	}
	if (bMayReuseRig && IsValid(OutCamera))
	{
		FGKitSpawnedContextRigCacheEntry& CacheEntry = SpawnedContextRigs.FindOrAdd(CacheKey);
		CacheEntry.Rig = Rig;
		CacheEntry.LastUsedSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		CacheEntry.IdleSinceSeconds = -1.0;
	}
	return IsValid(OutCamera);
}

bool AGKitCameraDirector::IsContextRigCached(const AActor* Rig) const
{
	if (!IsValid(Rig)) return false;
	for (const TPair<FString, FGKitSpawnedContextRigCacheEntry>& Entry : SpawnedContextRigs)
	{
		if (Entry.Value.Rig.Get() == Rig) return true;
	}
	return false;
}

bool AGKitCameraDirector::IsContextRigInUse(const AActor* Rig) const
{
	if (!IsValid(Rig)) return false;
	if (Rig == ViewTarget.Target || Rig == PendingViewTarget.Target || Rig == ExpectedViewTarget.Get()
		|| Rig == GetViewTarget() || Rig == GetActiveCameraSource() || Rig == ActiveContextSource.Get()
		|| Rig == BaseCameraSource.Get() || Rig == AppliedViewTarget.Get()) return true;
	if (RetiringContextRigs.Contains(const_cast<AActor*>(Rig))) return true;
	for (const AGKitTargetCameraActor* RetiringCamera : RetiringCustomRigCameras)
	{
		if (RetiringCamera == Rig) return true;
	}
	for (const FGuid& Handle : CameraRequestOrder)
	{
		if (CameraRequestSources.FindRef(Handle).Source.Get() == Rig) return true;
	}
	return false;
}

void AGKitCameraDirector::PruneSpawnedContextRigCache()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	if (Now < NextRuntimeRigCachePruneSeconds) return;
	NextRuntimeRigCachePruneSeconds = Now + 1.0;

	// Context requests load the configured asset before a rig can enter this cache.
	// Avoid synchronous asset loading in the Director's per-frame update path.
	const UGKitCameraConfiguration* Configuration = CameraConfiguration.Get();
	const int32 MaximumIdleRigs = Configuration ? FMath::Max(0, Configuration->MaximumIdleRuntimeRigs) : 4;
	const double IdleTimeout = Configuration ? FMath::Max(0.0f, Configuration->RuntimeRigIdleTimeoutSeconds) : 90.0;

	TArray<FString> KeysToRemove;
	for (TPair<FString, FGKitSpawnedContextRigCacheEntry>& Entry : SpawnedContextRigs)
	{
		AActor* Rig = Entry.Value.Rig.Get();
		if (!IsValid(Rig))
		{
			KeysToRemove.Add(Entry.Key);
			continue;
		}
		if (IsContextRigInUse(Rig))
		{
			Entry.Value.IdleSinceSeconds = -1.0;
			Entry.Value.LastUsedSeconds = Now;
			continue;
		}
		if (Entry.Value.IdleSinceSeconds < 0.0) Entry.Value.IdleSinceSeconds = Now;
		if (IdleTimeout > 0.0 && Now - Entry.Value.IdleSinceSeconds >= IdleTimeout)
			KeysToRemove.Add(Entry.Key);
	}

	const auto RemoveAndDestroy = [this](const FString& Key)
	{
		const FGKitSpawnedContextRigCacheEntry Entry = SpawnedContextRigs.FindRef(Key);
		SpawnedContextRigs.Remove(Key);
		if (AActor* Rig = Entry.Rig.Get(); IsValid(Rig) && Rig->GetOwner() == GetOwningLocalController()) Rig->Destroy();
	};
	for (const FString& Key : KeysToRemove) RemoveAndDestroy(Key);

	while (true)
	{
		int32 IdleRigCount = 0;
		const FString* LeastRecentlyUsedKey = nullptr;
		double LeastRecentlyUsedTime = TNumericLimits<double>::Max();
		for (const TPair<FString, FGKitSpawnedContextRigCacheEntry>& Entry : SpawnedContextRigs)
		{
			AActor* Rig = Entry.Value.Rig.Get();
			if (!IsValid(Rig) || Entry.Value.IdleSinceSeconds < 0.0 || IsContextRigInUse(Rig)) continue;
			++IdleRigCount;
			if (Entry.Value.LastUsedSeconds < LeastRecentlyUsedTime)
			{
				LeastRecentlyUsedTime = Entry.Value.LastUsedSeconds;
				LeastRecentlyUsedKey = &Entry.Key;
			}
		}
		if (IdleRigCount <= MaximumIdleRigs || !LeastRecentlyUsedKey) break;
		const FString KeyToRemove = *LeastRecentlyUsedKey;
		RemoveAndDestroy(KeyToRemove);
	}
}

void AGKitCameraDirector::RetireActiveContextRigIfNeeded(AActor* NewSource)
{
	AActor* CurrentRig = GetActiveCameraSource();
	if (!IsValid(CurrentRig) || CurrentRig == NewSource || CurrentRig == BaseCameraSource.Get()
		|| CurrentRig->GetOwner() != GetOwningLocalController() || IsContextRigCached(CurrentRig)) return;
	for (const FGuid& Handle : CameraRequestOrder)
	{
		if (CameraRequestSources.FindRef(Handle).Source.Get() == CurrentRig) return;
	}
	if (Cast<AGKitTargetCameraActor>(CurrentRig)) RetiringCustomRigCameras.AddUnique(Cast<AGKitTargetCameraActor>(CurrentRig));
	else RetiringContextRigs.AddUnique(CurrentRig);
}

void AGKitCameraDirector::RetireReleasedContextRigIfNeeded(AActor* ReleasedSource)
{
	AActor* ReleasedRig = ReleasedSource;
	if (!IsValid(ReleasedRig) || ReleasedRig == GetActiveCameraSource() || ReleasedRig == BaseCameraSource.Get()
		|| ReleasedRig->GetOwner() != GetOwningLocalController() || IsContextRigCached(ReleasedRig)) return;
	for (const FGuid& Handle : CameraRequestOrder)
	{
		const FGKitCameraRequestRecord* Entry = CameraRequestSources.Find(Handle);
		if (Entry && Entry->Source.Get() == ReleasedRig) return;
	}
	if (AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(ReleasedRig))
		RetiringCustomRigCameras.AddUnique(TargetRig);
	else
		RetiringContextRigs.AddUnique(ReleasedRig);
}

bool AGKitCameraDirector::ApplyContextSelection(UGKitCameraContextDefinition* Context, AActor* Source, UCameraComponent* Camera,
	const FViewTargetTransitionParams& Transition, const bool bApplyMode, const FName ModeId)
{
	if (!IsValid(Source) || (IsValid(Camera) && Camera->GetOwner() != Source) || !RegisterCameraSource(Source, Camera)) return false;
	RetireActiveContextRigIfNeeded(Source);
	AActor* Target = nullptr;
	const AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(Source);
	UGKitCameraOperatorComponent* Operator = GetCameraOperator(Source, true);
	if (TargetRig)
	{
		Target = TargetRig->GetTarget();
		if (!IsValid(Target)) Target = Source;
	}
	else if (Operator && Operator->GetCameraAnchor())
	{
		Target = Operator->GetCameraAnchor()->TargetActor;
		if (!IsValid(Target) && IsValid(Operator->GetCameraAnchor()->TargetComponent))
			Target = Operator->GetCameraAnchor()->TargetComponent->GetOwner();
		if (!IsValid(Target)) Target = Source;
	}
	else Target = Source;
	if (bApplyMode && !ModeId.IsNone() && (!IsValid(Operator) || !Operator->SetActiveProfile(ModeId, 0.0f))) return false;

	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewTarget = Target;
	ActiveContextSource = Source;
	CameraViewMode = TargetRig || Operator
		? (Cast<AGKitThirdPersonCameraActor>(Source) ? EGKitCameraMode::ThirdPerson : EGKitCameraMode::CustomRig)
		: EGKitCameraMode::Scene;
	CustomRigCamera = const_cast<AGKitTargetCameraActor*>(TargetRig);
	ThirdPersonCamera = Cast<AGKitThirdPersonCameraActor>(Source);
	SceneCameraSource = (TargetRig || Operator) ? nullptr : Camera;
	APlayerController* Controller = GetOwningLocalController();
	bSceneCameraFromPossessedPawn = Controller &&
		(Source == Controller->GetPawn() || (IsValid(Camera) && Camera->GetOwner() == Controller->GetPawn()));
	ActiveContext = Context;
	if (Operator)
	{
		bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
		if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
		SynchronizeControlRotationFromOperator(Operator);
	}
	else if (AGKitThirdPersonCameraActor* LegacyThirdPerson = Cast<AGKitThirdPersonCameraActor>(Source))
	{
		bCameraControlPolicyActive = true;
		CameraControlPolicy = LegacyThirdPerson->GetThirdPersonStance() == EGKitThirdPersonStance::Lowered
			? EGKitCameraControlPolicy::MovementOriented : EGKitCameraControlPolicy::CameraFacing;
	}
	else
	{
		bCameraControlPolicyActive = false;
	}
	Source->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

FGuid AGKitCameraDirector::RequestCameraContext(UGKitCameraContextDefinition* Context, const FGKitCameraContextRequestParams& Params)
{
	if (!IsValid(Context) || IsExternalCameraControlActive() || bCinematicActive) return FGuid();
	// Capture an explicitly selected legacy/base source before context initialization can mutate
	// a reused rig's active profile or tracking target.
	if (CameraRequestOrder.Num() == 0 && !ActiveFocusHandle.IsValid() && !IsValid(FocusCamera))
	{
		CaptureCurrentViewAsBaseCamera();
	}
	FViewTargetTransitionParams Transition = GetDefaultViewTransition();
	if (Context->bOverrideTransition) Transition = Context->MakeTransition();
	if (Params.bOverrideTransition) Transition = Params.Transition;
	AActor* Source = nullptr;
	UCameraComponent* Camera = nullptr;
	AActor* OwnedRig = nullptr;
	if (!InitializeCameraContext(Context, Params, &Transition, Source, Camera, OwnedRig))
	{
		if (IsValid(OwnedRig) && !IsContextRigCached(OwnedRig)) OwnedRig->Destroy();
		return FGuid();
	}
	bool bOverrideAmbiguous = false;
	const FGKitPawnCameraContextOverride* PawnOverride = FindPawnContextOverride(Context, bOverrideAmbiguous);
	if (bOverrideAmbiguous) PawnOverride = nullptr;
	UGKitCameraOperatorComponent* SourceOperator = GetCameraOperator(Source);
	const FName EffectiveInitialMode = IsValid(SourceOperator) ? SourceOperator->GetActiveProfile() : NAME_None;

	const FGuid Handle = FGuid::NewGuid();
	FGKitCameraRequestRecord RequestRecord;
	RequestRecord.Context = Context;
	RequestRecord.Source = Source;
	CameraRequestSources.Add(Handle, RequestRecord);
	AActor* RequestTarget = IsValid(Params.TargetActor) ? Params.TargetActor.Get()
		: (IsValid(Params.TargetComponent) ? Params.TargetComponent->GetOwner() : nullptr);
	if (!IsValid(RequestTarget))
	{
		if (const AGKitTargetCameraActor* LegacySource = Cast<AGKitTargetCameraActor>(Source)) RequestTarget = LegacySource->GetTarget();
		else if (SourceOperator && SourceOperator->GetCameraAnchor())
		{
			RequestTarget = SourceOperator->GetCameraAnchor()->TargetActor;
			if (!IsValid(RequestTarget) && IsValid(SourceOperator->GetCameraAnchor()->TargetComponent))
				RequestTarget = SourceOperator->GetCameraAnchor()->TargetComponent->GetOwner();
		}
	}
	if (!IsValid(RequestTarget)) RequestTarget = Source;
	CameraRequestTargets.Add(Handle, RequestTarget);
	CameraRequestModes.Add(Handle, Cast<AGKitTargetCameraActor>(Source) || SourceOperator
		? (Cast<AGKitThirdPersonCameraActor>(Source) ? EGKitCameraMode::ThirdPerson : EGKitCameraMode::CustomRig)
		: EGKitCameraMode::Scene);
	CameraRequestOperatorModes.Add(Handle, EffectiveInitialMode);
	CameraRequestOrder.Add(Handle);
	if (!ApplyContextSelection(Context, Source, Camera, Transition, false, NAME_None))
	{
		CameraRequestOrder.Remove(Handle);
		CameraRequestSources.Remove(Handle);
		CameraRequestTargets.Remove(Handle);
		CameraRequestModes.Remove(Handle);
		CameraRequestOperatorModes.Remove(Handle);
		if (IsValid(OwnedRig) && !IsContextRigCached(OwnedRig)) OwnedRig->Destroy();
		return FGuid();
	}
	return Handle;
}

bool AGKitCameraDirector::ActivateCameraRequest(const FGuid Handle, const FViewTargetTransitionParams& Transition)
{
	const FGKitCameraRequestRecord* Entry = CameraRequestSources.Find(Handle);
	AActor* Source = Entry ? Entry->Source.Get() : nullptr;
	UGKitCameraContextDefinition* Context = Entry ? Entry->Context.Get() : nullptr;
	if (!IsValid(Source) || !IsValid(Context)) return false;

	APlayerController* Controller = GetOwningLocalController();
	const bool bWasSameSource = GetActiveCameraSource() == Source;
	if (CameraRequestTargets.Contains(Handle) && !CameraRequestTargets.FindRef(Handle).IsValid()) return false;
	const AActor* RequestedTarget = CameraRequestTargets.FindRef(Handle).Get();
	AActor* Target = IsValid(RequestedTarget) ? const_cast<AActor*>(RequestedTarget) : Source;
	const EGKitCameraMode* Mode = CameraRequestModes.Find(Handle);
	if (!Mode) return false;
	RetireActiveContextRigIfNeeded(Source);

	UCameraComponent* Camera = nullptr;
	if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredCameraSources.Find(TWeakObjectPtr<AActor>(Source)))
	{
		Camera = Registered->Get();
	}

	CameraViewMode = *Mode;
	if (AGKitTargetCameraActor* Rig = Cast<AGKitTargetCameraActor>(Source))
	{
		CustomRigCamera = Rig;
		ThirdPersonCamera = Cast<AGKitThirdPersonCameraActor>(Rig);
	}
	else
	{
		CustomRigCamera = nullptr;
		ThirdPersonCamera = nullptr;
	}
	ActiveContextSource = Source;

	const FName OperatorMode = CameraRequestOperatorModes.FindRef(Handle);
	if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(Source))
	{
		const float LocalProfileBlend = bWasSameSource ? FMath::Max(0.0f, Transition.BlendTime) : 0.0f;
		if (!OperatorMode.IsNone() && !Operator->SetActiveProfile(OperatorMode, LocalProfileBlend)) return false;
		bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
		if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
		SynchronizeControlRotationFromOperator(Operator);
	}
	else if (AGKitThirdPersonCameraActor* LegacyThirdPerson = Cast<AGKitThirdPersonCameraActor>(Source))
	{
		bCameraControlPolicyActive = true;
		CameraControlPolicy = LegacyThirdPerson->GetThirdPersonStance() == EGKitThirdPersonStance::Lowered
			? EGKitCameraControlPolicy::MovementOriented : EGKitCameraControlPolicy::CameraFacing;
	}
	else
	{
		bCameraControlPolicyActive = false;
	}

	if (AActor* OldTarget = CameraViewTarget.Get(); OldTarget && OldTarget != Target)
	{
		OldTarget->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}
	CameraViewTarget = Target;
	ActiveContext = Context;
	SceneCameraSource = CameraViewMode == EGKitCameraMode::Scene ? Camera : nullptr;
	bSceneCameraFromPossessedPawn = Controller &&
		(Source == Controller->GetPawn() || (IsValid(Camera) && Camera->GetOwner() == Controller->GetPawn()));
	Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::RestoreBaseCameraRequest(const FViewTargetTransitionParams& Transition)
{
	if (IsBaseCameraActivationBlocked())
	{
		// A focus/cinematic owner still controls the visible view. The base remains ready for its
		// normal handoff after that owner releases control.
		return true;
	}

	APlayerController* Controller = GetOwningLocalController();
	APawn* CurrentPawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
	const bool bBasePawnMatches = !BaseCameraPawn.IsStale() && CurrentPawn == BaseCameraPawn.Get();
	const bool bBaseSourceValid = bBaseCameraResolved && IsValid(BaseCameraSource.Get())
		&& IsValid(BaseCameraTarget.Get())
		&& !BaseCameraComponent.IsStale()
		&& (!BaseCameraComponent.IsValid() || BaseCameraComponent->GetOwner() == BaseCameraSource.Get());
	if (IsValid(CurrentPawn) && (!bBasePawnMatches || !bBaseSourceValid))
	{
		ResolveBaseCamera(CurrentPawn, true);
	}
	else if (!IsValid(CurrentPawn) && (BaseCameraPawn.IsValid() || BaseCameraPawn.IsStale()))
	{
		ClearBaseCamera();
	}

	if (!bBaseCameraResolved || !IsValid(BaseCameraSource.Get()))
	{
		ClearBaseCamera();
		return ApplySafeCameraFallback(Transition);
	}

	const bool bRestored = ActivateBaseCamera(Transition);
	if (!bRestored)
	{
		ClearBaseCamera();
		return ApplySafeCameraFallback(Transition);
	}
	return true;
}

bool AGKitCameraDirector::ReleaseCameraRequest(const FGuid Handle)
{
	return ReleaseCameraRequestWithTransition(Handle, GetDefaultViewTransition());
}

bool AGKitCameraDirector::ReleaseCameraRequestWithTransition(const FGuid Handle, const FViewTargetTransitionParams& Transition)
{
	const int32 Index = CameraRequestOrder.IndexOfByKey(Handle);
	if (Index == INDEX_NONE) return false;
	const bool bWasTop = Index == CameraRequestOrder.Num() - 1;
	AActor* ReleasedSource = CameraRequestSources.FindRef(Handle).Source.Get();
	CameraRequestOrder.RemoveAt(Index);
	CameraRequestSources.Remove(Handle);
	CameraRequestTargets.Remove(Handle);
	CameraRequestModes.Remove(Handle);
	CameraRequestOperatorModes.Remove(Handle);
	if (!bWasTop)
	{
		RetireReleasedContextRigIfNeeded(ReleasedSource);
		return true;
	}
	if (CameraRequestOrder.Num() > 0)
	{
		while (CameraRequestOrder.Num() > 0)
		{
			const FGuid Previous = CameraRequestOrder.Last();
			if (ActivateCameraRequest(Previous, Transition)) return true;
			AActor* InvalidSource = CameraRequestSources.FindRef(Previous).Source.Get();
			CameraRequestOrder.Pop();
			CameraRequestSources.Remove(Previous);
			CameraRequestTargets.Remove(Previous);
			CameraRequestModes.Remove(Previous);
			CameraRequestOperatorModes.Remove(Previous);
			RetireReleasedContextRigIfNeeded(InvalidSource);
		}
		return RestoreBaseCameraRequest(Transition);
	}
	return RestoreBaseCameraRequest(Transition);
}

bool AGKitCameraDirector::SetActiveCameraMode(const FName ModeId, const float BlendSeconds)
{
	if (ModeId.IsNone()) return false;
	UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
	if (!IsValid(Operator) || !Operator->SetActiveProfile(ModeId, BlendSeconds)) return false;
	bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
	if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
	SynchronizeControlRotationFromOperator(Operator);
	BroadcastCameraControlPolicy();
	return true;
}

FName AGKitCameraDirector::GetActiveCameraMode() const
{
	const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
	return IsValid(Operator) ? Operator->GetActiveProfile() : NAME_None;
}

void AGKitCameraDirector::RefreshActiveCameraEvents(UGKitCameraContextDefinition* Context)
{
	AActor* Source = GetActiveCameraSource();
	UCameraComponent* Camera = GetActiveCameraComponent();
	if (LastBroadcastSource.Get() == Source && LastBroadcastCamera.Get() == Camera && LastBroadcastContext.Get() == Context) return;
	LastBroadcastSource = Source;
	LastBroadcastCamera = Camera;
	LastBroadcastContext = Context;
	OnActiveCameraSourceChanged.Broadcast(Source, Camera, Context);
}

bool AGKitCameraDirector::ActivateThirdPersonCamera(
	TSubclassOf<AGKitThirdPersonCameraActor> ThirdPersonRigClass, AActor* TargetActor,
	const FViewTargetTransitionParams& Transition, USceneComponent* TargetPivotComponent)
{
	APlayerController* Controller = GetOwningLocalController();
	AGKitCameraDirector* Manager = this;
	UClass* RigClass = ThirdPersonRigClass ? ThirdPersonRigClass.Get() : AGKitThirdPersonCameraActor::StaticClass();
	if (!Controller || !Manager || !RigClass || !RigClass->IsChildOf(AGKitThirdPersonCameraActor::StaticClass())
		|| !IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()
		|| (TargetPivotComponent && (TargetPivotComponent->GetOwner() != TargetActor || TargetPivotComponent->GetWorld() != GetWorld()))
		|| bCinematicActive || ActiveFocusHandle.IsValid() || Manager->IsExternalCameraControlActive())
	{
		return false;
	}

	AGKitThirdPersonCameraActor* PreviousThirdPersonCamera = ThirdPersonCamera;
	AGKitThirdPersonCameraActor* RequestedCamera = ThirdPersonCamera;
	bool bCreatedCamera = false;
	if (!IsValid(RequestedCamera) || RequestedCamera->GetClass() != RigClass)
	{
		FActorSpawnParameters Params;
		Params.Owner = Controller;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		RequestedCamera = GetWorld()->SpawnActor<AGKitThirdPersonCameraActor>(RigClass,
			TargetActor->GetActorLocation(), Controller->GetControlRotation(), Params);
		if (!IsValid(RequestedCamera)) return false;
		bCreatedCamera = true;
	}

	const bool bWasActiveThirdPerson = CameraViewMode == EGKitCameraMode::ThirdPerson
		&& CustomRigCamera == RequestedCamera && RequestedCamera->GetTarget() == TargetActor;
	if (RequestedCamera->GetTarget() != TargetActor)
	{
		RequestedCamera->SetTarget(TargetActor, false);
	}
	if (!RequestedCamera->SetTargetPivotComponent(TargetPivotComponent))
	{
		if (bCreatedCamera) RequestedCamera->Destroy();
		return false;
	}
	if (!RequestedCamera->HasValidTarget())
	{
		if (bCreatedCamera) RequestedCamera->Destroy();
		return false;
	}

	if (!bWasActiveThirdPerson)
	{
		FRotator StartRotation = Controller->GetControlRotation();
		if (CameraViewMode == EGKitCameraMode::None)
		{
			StartRotation = RequestedCamera->GetInitialCameraRotation();
			StartRotation.Yaw += TargetActor->GetActorRotation().Yaw;
		}
		else if (CameraViewMode == EGKitCameraMode::Scene && IsValid(SceneCameraSource.Get())
			&& SceneCameraSource->bUsePawnControlRotation && SceneCameraSource->GetOwner() == Controller->GetPawn())
		{
			StartRotation = Controller->GetControlRotation();
		}
		else if (AGKitTargetCameraActor* CurrentRig = GetActiveTargetCamera();
			IsValid(CurrentRig) && CurrentRig != RequestedCamera)
		{
			StartRotation = CurrentRig->GetCameraRotation();
		}
		else if (CameraViewMode != EGKitCameraMode::None)
		{
			FVector CurrentLocation;
			FRotator CurrentRotation;
			if (GetPlayerViewpoint(CurrentLocation, CurrentRotation)) StartRotation = CurrentRotation;
		}
		RequestedCamera->SetCameraRotation(StartRotation, true);
		const UGKitCameraOperatorComponent* RequestedOperator = GetCameraOperator(RequestedCamera);
		const EGKitCameraControlRotationSyncPolicy SyncPolicy = IsValid(RequestedOperator)
			? RequestedOperator->GetControlRotationSyncPolicy()
			: EGKitCameraControlRotationSyncPolicy::CameraLook;
		ApplyControlRotationSync(SyncPolicy, RequestedCamera->GetCameraRotation());
	}

	if (bCreatedCamera)
	{
		if (IsValid(PreviousThirdPersonCamera))
		{
			if (CameraViewMode == EGKitCameraMode::ThirdPerson && CustomRigCamera == PreviousThirdPersonCamera)
			{
				RetiringCustomRigCameras.AddUnique(PreviousThirdPersonCamera);
			}
			else
			{
				PreviousThirdPersonCamera->Destroy();
			}
		}
		ThirdPersonCamera = RequestedCamera;
	}
	RetireCustomRigIfReplaced(RequestedCamera);
	if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CustomRigCamera = RequestedCamera;
	CameraViewMode = EGKitCameraMode::ThirdPerson;
	CameraViewTarget = TargetActor;
	SceneCameraSource.Reset();
	ActiveContext = nullptr;
	bSceneCameraFromPossessedPawn = false;
	TargetActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraControlPolicy = RequestedCamera->GetThirdPersonStance() == EGKitThirdPersonStance::Lowered
		? EGKitCameraControlPolicy::MovementOriented : EGKitCameraControlPolicy::CameraFacing;
	bCameraControlPolicyActive = true;
	const bool bApplied = ApplyCameraViewRequest(&Transition);
	return bApplied;
}

bool AGKitCameraDirector::SwitchThirdPersonPerspective(const bool bThirdPerson,
	TSubclassOf<AGKitTargetCameraActor> ThirdPersonRigClass, UCameraComponent* FirstPersonCamera,
	const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	AGKitCameraDirector* Manager = this;
	if (!Controller || !IsValid(Pawn) || bCinematicActive || ActiveFocusHandle.IsValid()
		|| (Manager && Manager->IsExternalCameraControlActive())
		|| (InputRouter.IsValid() && !InputRouter->IsCameraInputAvailable())) return false;
	if (bThirdPerson)
	{
		UClass* RequestedClass = ThirdPersonRigClass.Get();
		if (RequestedClass && !RequestedClass->IsChildOf(AGKitThirdPersonCameraActor::StaticClass())) return false;
		return ActivateThirdPersonCamera(TSubclassOf<AGKitThirdPersonCameraActor>(RequestedClass), Pawn, Transition);
	}
	else
	{
		if (!IsValid(FirstPersonCamera) || FirstPersonCamera->GetOwner() != Pawn || !FirstPersonCamera->bUsePawnControlRotation) return false;
		if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
		{
			SynchronizeControlRotationFromOperator(Operator);
		}
		else if (AGKitTargetCameraActor* CurrentRig = GetActiveTargetCamera())
		{
			ApplyControlRotationSync(EGKitCameraControlRotationSyncPolicy::CameraLook, CurrentRig->GetCameraRotation());
		}
		const bool bApplied = SetSceneCameraWithTransition(FirstPersonCamera, Transition);
		return bApplied;
	}
}

AActor* AGKitCameraDirector::GetCurrentCameraTarget() const
{
	if (ActiveFocusHandle.IsValid()) return FocusViewTarget.Get();
	if (CameraViewMode == EGKitCameraMode::Scene)
	{
		const UCameraComponent* Camera = SceneCameraSource.Get();
		return IsValid(Camera) ? Camera->GetOwner() : CameraViewTarget.Get();
	}
	return CameraViewTarget.Get();
}

AActor* AGKitCameraDirector::GetActiveCameraSource() const
{
	if (bExternalCameraControl) return GetViewTarget();
	if (IsValid(FocusCamera)) return FocusCamera;
	if (CameraViewMode == EGKitCameraMode::Follow) return FollowCamera;
	if (CameraViewMode == EGKitCameraMode::Orbit) return OrbitCamera;
	if (CameraViewMode == EGKitCameraMode::CustomRig) return IsValid(CustomRigCamera) ? CustomRigCamera.Get() : ActiveContextSource.Get();
	if (CameraViewMode == EGKitCameraMode::ThirdPerson) return ThirdPersonCamera;
	return CameraViewTarget.Get();
}

UCameraComponent* AGKitCameraDirector::GetActiveCameraComponent() const
{
	if (bExternalCameraControl)
	{
		AActor* ExternalSource = GetViewTarget();
		if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredCameraSources.Find(TWeakObjectPtr<AActor>(ExternalSource))) return Registered->Get();
		return nullptr;
	}
	if (CameraViewMode == EGKitCameraMode::Scene && IsValid(SceneCameraSource.Get())) return SceneCameraSource.Get();
	if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource())) return Operator->GetCamera();
	if (AGKitTargetCameraActor* CameraRig = GetActiveTargetCamera()) return CameraRig->GetAuthoredCameraComponent();
	AActor* Source = GetActiveCameraSource();
	if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredCameraSources.Find(TWeakObjectPtr<AActor>(Source)))
	{
		return Registered->Get();
	}
	return nullptr;
}

bool AGKitCameraDirector::GetPlayerViewpoint(FVector& Location, FRotator& Rotation) const
{
	if (APlayerController* Controller = GetOwningLocalController())
	{
		Controller->GetPlayerViewPoint(Location, Rotation);
		return !Location.ContainsNaN() && !Rotation.ContainsNaN();
	}
	Location = FVector::ZeroVector;
	Rotation = FRotator::ZeroRotator;
	return false;
}

void AGKitCameraDirector::SetCameraControlPolicy(const EGKitCameraControlPolicy Policy)
{
	CameraControlPolicy = Policy;
	bCameraControlPolicyActive = true;
	BroadcastCameraControlPolicy();
}

FRotator AGKitCameraDirector::GetCameraControlViewRotation() const
{
	if (CameraViewMode == EGKitCameraMode::ThirdPerson && IsValid(ThirdPersonCamera))
	{
		return ThirdPersonCamera->GetCameraRotation();
	}
	if (CameraViewMode == EGKitCameraMode::CustomRig)
	{
		if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
		{
			return Operator->GetViewRotation();
		}
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	if (GetPlayerViewpoint(ViewLocation, ViewRotation)) return ViewRotation;
	if (APlayerController* Controller = GetOwningLocalController()) return Controller->GetControlRotation();
	return FRotator::ZeroRotator;
}

bool AGKitCameraDirector::GetActivePawnRotationPolicy(FGKitCameraPawnRotationPolicy& Policy) const
{
	if (bExternalCameraControl || bCinematicActive) return false;
	if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
	{
		// Pawn policy is discrete and follows the requested mode; camera framing blends independently.
		if (!Operator->IsRequestedControlPolicyEnabled()) return false;
		Policy = Operator->GetRequestedPawnRotationPolicy();
		return true;
	}
	if (!bCameraControlPolicyActive) return false;
	Policy = FGKitCameraPawnRotationPolicy();
	switch (CameraControlPolicy)
	{
	case EGKitCameraControlPolicy::MovementOriented:
		Policy.ID = TEXT("MovementAlign");
		Policy.bOrientRotationToMovement = true;
		break;
	case EGKitCameraControlPolicy::CameraFacing:
		Policy.ID = TEXT("AlwaysAlign");
		Policy.bUseControllerRotationYaw = true;
		break;
	default:
		Policy.ID = TEXT("Independent");
		break;
	}
	return true;
}

float AGKitCameraDirector::GetActivePawnRotationInterpolationSpeed() const
{
	if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
	{
		return Operator->IsRequestedControlPolicyEnabled() ? Operator->GetRequestedPawnRotationInterpolationSpeed() : 0.0f;
	}
	return bCameraControlPolicyActive ? 8.0f : 0.0f;
}

void AGKitCameraDirector::BroadcastCameraControlPolicy()
{
	OnCameraControlPolicyChanged.Broadcast(CameraControlPolicy, GetCameraControlViewRotation());
}

bool AGKitCameraDirector::SetThirdPersonStance(const EGKitThirdPersonStance Stance, const float BlendSpeed)
{
	if (!IsValid(ThirdPersonCamera)) return false;
	ThirdPersonCamera->SetThirdPersonStance(Stance, BlendSpeed);
	if (CameraViewMode != EGKitCameraMode::ThirdPerson || CustomRigCamera != ThirdPersonCamera) return true;

	const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
	const EGKitCameraControlRotationSyncPolicy SyncPolicy = IsValid(Operator)
		? Operator->GetControlRotationSyncPolicy() : EGKitCameraControlRotationSyncPolicy::CameraLook;
	ApplyControlRotationSync(SyncPolicy, ThirdPersonCamera->GetCameraRotation());
	CameraControlPolicy = Stance == EGKitThirdPersonStance::Lowered
		? EGKitCameraControlPolicy::MovementOriented : EGKitCameraControlPolicy::CameraFacing;
	bCameraControlPolicyActive = true;
	BroadcastCameraControlPolicy();
	return true;
}

bool AGKitCameraDirector::SetActiveCameraProfile(const FName ProfileId, const float BlendTime)
{
	UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
	if (!IsValid(Operator) || !Operator->SetActiveProfile(ProfileId, BlendTime)) return false;
	bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
	if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
	SynchronizeControlRotationFromOperator(Operator);
	BroadcastCameraControlPolicy();
	return true;
}

FName AGKitCameraDirector::GetActiveCameraProfile() const
{
	const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
	return IsValid(Operator) ? Operator->GetActiveProfile() : NAME_None;
}

bool AGKitCameraDirector::GetCameraRelativeMovementBasis(FVector& Forward, FVector& Right) const
{
	Forward = FVector::ZeroVector;
	Right = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	bool bHasViewRotation = false;

	if (CameraViewMode == EGKitCameraMode::ThirdPerson && IsValid(ThirdPersonCamera))
	{
		ViewRotation = ThirdPersonCamera->GetCameraRotation();
		bHasViewRotation = !ViewRotation.ContainsNaN();
	}
	else if (CameraViewMode == EGKitCameraMode::Scene && IsValid(SceneCameraSource.Get())
		&& SceneCameraSource->bUsePawnControlRotation)
	{
		if (APlayerController* Controller = GetOwningLocalController())
		{
			ViewRotation = Controller->GetControlRotation();
			bHasViewRotation = true;
		}
	}
	FVector ViewLocation;
	if (!bHasViewRotation) bHasViewRotation = GetPlayerViewpoint(ViewLocation, ViewRotation);
	if (!bHasViewRotation || ViewRotation.ContainsNaN())
	{
		if (APlayerController* Controller = GetOwningLocalController())
		{
			ViewRotation = Controller->GetControlRotation();
			bHasViewRotation = !ViewRotation.ContainsNaN();
		}
	}
	if (!bHasViewRotation) return false;

	const FRotationMatrix YawRotation(FRotator(0.0f, ViewRotation.Yaw, 0.0f));
	Forward = YawRotation.GetUnitAxis(EAxis::X);
	Right = YawRotation.GetUnitAxis(EAxis::Y);
	return true;
}

bool AGKitCameraDirector::SnapCameraToTarget(const FViewTargetTransitionParams& Transition)
{
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->SnapToTarget();
	return ApplyCameraViewRequest(&Transition);
}

AGKitTargetCameraActor* AGKitCameraDirector::GetActiveTargetCamera() const
{
	if (IsValid(FocusCamera)) return FocusCamera;
	if (CameraViewMode == EGKitCameraMode::Orbit) return OrbitCamera;
	if (CameraViewMode == EGKitCameraMode::Follow) return FollowCamera;
	if (CameraViewMode == EGKitCameraMode::CustomRig) return CustomRigCamera;
	if (CameraViewMode == EGKitCameraMode::ThirdPerson) return ThirdPersonCamera;
	return nullptr;
}

void AGKitCameraDirector::AddOrbitInput(const FVector2D Axis)
{
	if ((CameraViewMode != EGKitCameraMode::Orbit && CameraViewMode != EGKitCameraMode::ThirdPerson && CameraViewMode != EGKitCameraMode::CustomRig)
		|| !InputRouter.IsValid() || !InputRouter->IsCameraInputAvailable()) return;
	if (CameraViewMode == EGKitCameraMode::CustomRig)
	{
		if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
		{
			const float Delta = GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
			Operator->AddLookInput(Axis * GamepadLookDegreesPerSecond * Delta);
			return;
		}
	}
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddOrbitInput(Axis);
}

void AGKitCameraDirector::AddCameraZoomInput(const float Axis)
{
	if (!InputRouter.IsValid() || !InputRouter->IsCameraInputAvailable()) return;
	if (CameraViewMode == EGKitCameraMode::CustomRig)
	{
		if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource()))
		{
			Operator->AddZoomInput(Axis);
			return;
		}
	}
	if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddZoomInput(Axis);
}

bool AGKitCameraDirector::IsCameraReady() const
{
	const AGKitCameraDirector* Manager = this;
	return Manager && Manager->IsCameraViewReady(CameraRequestRevision);
}

bool AGKitCameraDirector::IsCameraTransitionComplete() const
{
	const AGKitCameraDirector* Manager = this;
	return Manager && Manager->IsCameraRevisionTransitionComplete(CameraRequestRevision);
}

FString AGKitCameraDirector::GetCameraReadinessDiagnostic() const
{
	const AGKitCameraDirector* Manager = this;
	return Manager ? Manager->GetReadinessDiagnostic(CameraRequestRevision) : TEXT("GKit Player Camera Manager unavailable");
}

bool AGKitCameraDirector::MoveCameraRigToActor(AActor* TargetActor, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid)
{
	return CreateTemporaryCameraView(TargetActor, nullptr, ZoomDistance, Transition, Policy, OutTemporaryCameraGuid);
}

bool AGKitCameraDirector::MoveCameraRigToLocation(const FVector WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid)
{
	return CreateTemporaryCameraView(nullptr, &WorldLocation, ZoomDistance, Transition, Policy, OutTemporaryCameraGuid);
}

bool AGKitCameraDirector::CreateTemporaryCameraView(AActor* TargetActor, const FVector* WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid)
{
	OutGuid.Invalidate();
	const bool bActorTarget = IsValid(TargetActor) && TargetActor->GetWorld() == GetWorld();
	const bool bLocationTarget = WorldLocation && !WorldLocation->ContainsNaN();
	if (!GetOwningLocalController() || (!bActorTarget && !bLocationTarget) || ActiveFocusHandle.IsValid()
		|| IsValid(RetiringFocusCamera) || bCinematicHandoffPending || bCinematicActive
		|| (CameraViewMode != EGKitCameraMode::Follow && CameraViewMode != EGKitCameraMode::Orbit))
	{
		return false;
	}
	AGKitTargetCameraActor* BaseCamera = GetActiveTargetCamera();
	if (!IsValid(BaseCamera) || !BaseCamera->HasValidTarget()) return false;
	FActorSpawnParameters Params;
	Params.Owner = GetOwningLocalController();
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

bool AGKitCameraDirector::RestoreCameraTarget(const FGuid TemporaryCameraGuid, const FViewTargetTransitionParams& Transition)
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

void AGKitCameraDirector::ReleaseTemporaryCameraTarget(const bool bHoldPolicyUntilHandoff)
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

void AGKitCameraDirector::ApplyPresentationPolicy(const FGuid& PolicyOwner, const bool bBlockGameplayInput, const bool bBlockUIInput, const bool bHideHUD)
{
	if (UGKitInputRouterComponent* Router = InputRouter.Get()) Router->SetCameraInputBlocked(PolicyOwner, bBlockGameplayInput);
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(PolicyOwner, bBlockUIInput);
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

void AGKitCameraDirector::ClearPresentationPolicy(const FGuid& PolicyOwner, const bool bHideHUD)
{
	if (UGKitInputRouterComponent* Router = InputRouter.Get()) Router->ClearCameraInputPolicy(PolicyOwner);
	if (UGKitUIFlowSubsystem* Flow = UIFlow.Get())
	{
		Flow->SetTemporaryInputSuppressed(PolicyOwner, false);
		if (bHideHUD && bOwnsHiddenGameplayHUD)
		{
			if (UGKitUIRootWidget* Root = Flow->GetActiveUIRoot()) Root->SetGameplayHUDVisible(true);
			bOwnsHiddenGameplayHUD = false;
		}
	}
}

bool AGKitCameraDirector::PlayCinematic(ALevelSequenceActor* SequenceActor, const FGKitCinematicInputPolicy& InputPolicy)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!Controller || !IsValid(SequenceActor) || SequenceActor->GetWorld() != GetWorld() || bCinematicActive || bCinematicHandoffPending) return false;
	ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer();
	AGKitCameraDirector* Manager = this;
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

bool AGKitCameraDirector::StopCinematic()
{
	UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get();
	if (!bCinematicActive || !Player) return false;
	PendingCinematicEndReason = EGKitCinematicEndReason::Cancelled;
	if (Player->IsPlaying() || Player->IsPaused()) Player->Stop();
	else HandleCinematicStopped();
	return true;
}

bool AGKitCameraDirector::SkipCinematic()
{
	UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get();
	if (!bCinematicActive || !CinematicPolicy.bSkippable || bCinematicHandoffPending || !Player
		|| (!Player->IsPlaying() && !Player->IsPaused())) return false;
	PendingCinematicEndReason = EGKitCinematicEndReason::Skipped;
	Player->GoToEndAndStop();
	return true;
}

void AGKitCameraDirector::HandleCinematicFinished()
{
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get())
	{
		if (Player->IsPlaying()) return;
		if (Player->IsPaused()) return; // PauseAtEnd retains Sequencer ownership until Stop/Skip.
	}
	PendingCinematicEndReason = EGKitCinematicEndReason::Finished;
	HandleCinematicStopped();
}

void AGKitCameraDirector::HandleCinematicStopped()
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
	bool bHandoffApplied = false;
	if (bBaseCameraHandoffPending)
	{
		bBaseCameraHandoffPending = false;
		APlayerController* Controller = GetOwningLocalController();
		APawn* CurrentPawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
		const bool bBaseMatchesPawn = IsValid(CurrentPawn) && !BaseCameraPawn.IsStale()
			&& BaseCameraPawn.Get() == CurrentPawn && bBaseCameraResolved
			&& IsValid(BaseCameraSource.Get()) && IsValid(BaseCameraTarget.Get())
			&& !BaseCameraComponent.IsStale()
			&& (!BaseCameraComponent.IsValid() || BaseCameraComponent->GetOwner() == BaseCameraSource.Get());
		if (IsValid(CurrentPawn) && !bBaseMatchesPawn)
		{
			ResolveBaseCamera(CurrentPawn, true);
		}

		if (bBaseCameraResolved && IsValid(BaseCameraSource.Get()))
		{
			bHandoffApplied = ActivateBaseCamera(GetDefaultViewTransition());
		}
		if (!bHandoffApplied)
		{
			bHandoffApplied = ApplySafeCameraFallback(GetDefaultViewTransition());
		}
	}
	if (!bHandoffApplied && !ApplyCameraViewRequest()) FinishCinematicHandoff(false);
}

void AGKitCameraDirector::HandleCinematicActorDestroyed(AActor*)
{
	PendingCinematicEndReason = EGKitCinematicEndReason::Interrupted;
	if (UMovieSceneSequencePlayer* Player = ActiveCinematicPlayer.Get(); Player && (Player->IsPlaying() || Player->IsPaused())) Player->Stop();
	else HandleCinematicStopped();
}

void AGKitCameraDirector::FinishCinematicHandoff(const bool bCameraReady)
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

void AGKitCameraDirector::CleanupRetiringFocusCamera()
{
	if (IsValid(RetiringFocusCamera)) RetiringFocusCamera->Destroy();
	RetiringFocusCamera = nullptr;
}

void AGKitCameraDirector::SyncEnhancedInputBindings()
{
	APlayerController* Controller = GetOwningLocalController();
	UEnhancedInputComponent* EnhancedInput = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	UGKitInputProfile* Profile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	UInputAction* LookAction = Profile ? Profile->LookAction.LoadSynchronous() : nullptr;
	UInputAction* ZoomAction = Profile ? Profile->CameraZoomAction.LoadSynchronous() : nullptr;
	UInputAction* SkipAction = Profile ? Profile->CinematicSkipAction.LoadSynchronous() : nullptr;
	if (EnhancedInput == BoundInputComponent.Get() && LookAction == BoundLookAction.Get()
		&& ZoomAction == BoundZoomAction.Get() && SkipAction == BoundCinematicSkipAction.Get()) return;
	RemoveEnhancedInputBindings();
	if (!EnhancedInput) return;
	BoundInputComponent = EnhancedInput;
	if (LookAction)
	{
		const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ThisClass::HandleLookAction);
		LookBindingHandle = Binding.GetHandle(); bHasLookBinding = true; BoundLookAction = LookAction;
	}
	if (ZoomAction)
	{
		const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ThisClass::HandleZoomAction);
		ZoomBindingHandle = Binding.GetHandle(); bHasZoomBinding = true; BoundZoomAction = ZoomAction;
	}
	if (SkipAction)
	{
		const FEnhancedInputActionEventBinding& Binding = EnhancedInput->BindAction(SkipAction, ETriggerEvent::Started, this, &ThisClass::HandleCinematicSkipAction);
		CinematicSkipBindingHandle = Binding.GetHandle(); bHasCinematicSkipBinding = true; BoundCinematicSkipAction = SkipAction;
	}
	UE_LOG(LogGKitCameraDirectorManager, Log,
		TEXT("[CameraInputBindings][Frame=%llu] PC=%s Input=%s/%p Profile=%s Look=%s(%d) Zoom=%s(%d) Skip=%s(%d)"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Controller), *GetNameSafe(EnhancedInput), static_cast<const void*>(EnhancedInput),
		*GetNameSafe(Profile), *GetNameSafe(LookAction), bHasLookBinding, *GetNameSafe(ZoomAction), bHasZoomBinding,
		*GetNameSafe(SkipAction), bHasCinematicSkipBinding);
}

void AGKitCameraDirector::RemoveEnhancedInputBindings()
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

void AGKitCameraDirector::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	bLogNextLookInput = true;
	bLogNextZoomInput = true;
	APlayerController* Controller = GetOwningLocalController();
	UGKitInputProfile* Profile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	UE_LOG(LogGKitCameraDirectorManager, Log,
		TEXT("[PossessChanged][Frame=%llu] Old=%s New=%s ControllerPawn=%s PCInput=%s/%p Router=%s CameraInput=%d Profile=%s Mode=%d Source=%s Camera=%s Revision=%lld"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(OldPawn), *GetNameSafe(NewPawn),
		*GetNameSafe(Controller ? Controller->GetPawn() : nullptr),
		*GetNameSafe(Controller ? Controller->InputComponent : nullptr), static_cast<const void*>(Controller ? Controller->InputComponent : nullptr),
		*GetNameSafe(InputRouter.Get()), InputRouter.IsValid() && InputRouter->IsCameraInputAvailable(), *GetNameSafe(Profile),
		static_cast<int32>(CameraViewMode), *GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()),
		static_cast<long long>(CameraRequestRevision));
	if (!IsValid(NewPawn) && IsValid(OldPawn))
	{
		// UE emits this intermediate notification when Possess is repeated for the same Pawn.
		// Preserve camera/request state and resolve it once against Controller->GetPawn().
		bPossessionReconcilePending = true;
		PendingReleasedPawn = OldPawn;
		PendingCameraSource = GetActiveCameraSource();
		bPendingCameraSourceTrackedPawn = bSceneCameraFromPossessedPawn
			|| CameraViewTarget.Get() == OldPawn || IsCameraSourceTrackingPawn(PendingCameraSource.Get(), OldPawn);
		PendingPossessionController = Controller;
		SchedulePendingPossessionReconciliation();
		UE_LOG(LogGKitCameraDirectorManager, Log,
			TEXT("[PossessionReconcilePending][Frame=%llu] Pawn=%s CurrentPawn=%s CameraStatePreserved=1 DeferredCheck=%s"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(OldPawn),
			*GetNameSafe(Controller ? Controller->GetPawn() : nullptr),
			PendingPossessionTickerHandle.IsValid() ? TEXT("scheduled") : TEXT("unavailable"));
		return;
	}
	if (IsValid(NewPawn) && bPossessionReconcilePending)
	{
		// The new Pawn is already installed by the Controller; use the same pending resolver.
		ReconcilePendingPossessionChange();
		return;
	}
	ClearPendingPossessionReconciliation();
	ApplyPossessedPawnChange(NewPawn);
}

void AGKitCameraDirector::ApplyPossessedPawnChange(APawn* NewPawn)
{
	if (IsValid(NewPawn) && NewPawn == FollowPawn.Get())
	{
		// A same-Pawn possession is a lifecycle restart, not a camera source transition.
		BindPossessedPawnRestart(NewPawn);
		SyncCameraSync(NewPawn);
		return;
	}

	FollowPawn = NewPawn;
	BindPossessedPawnRestart(NewPawn);
	SyncCameraSync(NewPawn);
	const bool bMayFollowPossession = CameraRequestOrder.Num() == 0
		|| (IsValid(ActiveContext.Get()) && ActiveContext->bFollowPossession);
	if (IsValid(NewPawn))
	{
		// Always refresh the Base Camera for the newly possessed Pawn. A temporary context with
		// Follow Possession disabled remains visible while its underlying base source is updated.
		ResolveBaseCamera(NewPawn, !HasActiveTemporaryCameraRequest());
		if (bMayFollowPossession && (bCinematicActive || bCinematicHandoffPending || IsExternalCameraControlActive()))
		{
			bBaseCameraHandoffPending = true;
		}
		if (bMayFollowPossession && !IsBaseCameraActivationBlocked())
		{
			if (bBaseCameraResolved && IsValid(BaseCameraSource.Get()))
				ActivateBaseCamera(GetDefaultViewTransition());
			else if (!HasActiveTemporaryCameraRequest())
				ApplySafeCameraFallback(GetDefaultViewTransition());
		}
		else if (!HasActiveTemporaryCameraRequest() && !IsBaseCameraActivationBlocked())
		{
			// A stale request may have lost its source before EndPlay cleanup. Do not leave an
			// obsolete Pawn-linked ViewTarget active when the request stack has no valid owner.
			if (bBaseCameraResolved && IsValid(BaseCameraSource.Get()))
				ActivateBaseCamera(GetDefaultViewTransition());
			else
				ApplySafeCameraFallback(GetDefaultViewTransition());
		}
	}
	OnCameraPossessionResolved.Broadcast(NewPawn);
}

void AGKitCameraDirector::SchedulePendingPossessionReconciliation()
{
	if (!bPossessionReconcilePending)
	{
		return;
	}

	if (APlayerController* Controller = PendingPossessionController.Get())
	{
		Controller->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePendingPossessionControllerEndPlay);
	}
	if (!PendingPossessionTickerHandle.IsValid())
	{
		PendingPossessionTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::HandlePendingPossessionTicker));
	}
}

void AGKitCameraDirector::ClearPendingPossessionReconciliation()
{
	if (PendingPossessionTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PendingPossessionTickerHandle);
		PendingPossessionTickerHandle.Reset();
	}
	if (APlayerController* Controller = PendingPossessionController.Get())
	{
		Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePendingPossessionControllerEndPlay);
	}
	PendingPossessionController.Reset();
	PendingReleasedPawn.Reset();
	PendingCameraSource.Reset();
	bPendingCameraSourceTrackedPawn = false;
	bPossessionReconcilePending = false;
}

bool AGKitCameraDirector::HandlePendingPossessionTicker(float)
{
	PendingPossessionTickerHandle.Reset();
	ReconcilePendingPossessionChange();
	return false;
}

void AGKitCameraDirector::HandlePendingPossessionControllerEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (PendingPossessionController.HasSameIndexAndSerialNumber(TWeakObjectPtr<AActor>(Actor)))
	{
		ReconcilePendingPossessionChange(true);
	}
}

void AGKitCameraDirector::ReconcilePendingPossessionChange(const bool bControllerTearingDown, APawn* DestroyedPawn)
{
	if (!bPossessionReconcilePending)
	{
		return;
	}

	APawn* ReleasedPawn = PendingReleasedPawn.Get();
	const bool bReleasedPawnDestroyed = DestroyedPawn && PendingReleasedPawn.HasSameIndexAndSerialNumber(
		TWeakObjectPtr<APawn>(DestroyedPawn));
	if (bReleasedPawnDestroyed && !ReleasedPawn) ReleasedPawn = DestroyedPawn;
	AActor* PreviousCameraSource = PendingCameraSource.Get();
	const bool bPreviousSourceTrackedPawn = bPendingCameraSourceTrackedPawn;
	APlayerController* Controller = PendingPossessionController.Get();
	if (!IsValid(Controller)) Controller = GetOwningLocalController();
	const bool bControllerUnavailable = !IsValid(Controller) || Controller->IsActorBeingDestroyed();
	APawn* CurrentPawn = !bControllerTearingDown && !bControllerUnavailable ? Controller->GetPawn() : nullptr;
	if (bReleasedPawnDestroyed && CurrentPawn == DestroyedPawn) CurrentPawn = nullptr;
	ClearPendingPossessionReconciliation();

	if (!bControllerTearingDown && !bControllerUnavailable && IsValid(ReleasedPawn) && CurrentPawn == ReleasedPawn)
	{
		// Possess(same Pawn) completed before camera evaluation. No ViewTarget or request changes.
		FollowPawn = ReleasedPawn;
		UE_LOG(LogGKitCameraDirectorManager, Log,
			TEXT("[SamePawnRepossessNoChange][Frame=%llu] Pawn=%s Source=%s Camera=%s Revision=%lld"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(ReleasedPawn),
			*GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()),
			static_cast<long long>(CameraRequestRevision));
		return;
	}

	if (!bControllerTearingDown && !bControllerUnavailable && IsValid(CurrentPawn))
	{
		UE_LOG(LogGKitCameraDirectorManager, Log,
			TEXT("[PossessionChangedBeforePOV][Frame=%llu] Old=%s New=%s"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(ReleasedPawn), *GetNameSafe(CurrentPawn));
		ApplyPossessedPawnChange(CurrentPawn);
		return;
	}

	HandleConfirmedPossessionLoss(ReleasedPawn, PreviousCameraSource, bPreviousSourceTrackedPawn,
		bControllerTearingDown || bControllerUnavailable, bReleasedPawnDestroyed);
}

void AGKitCameraDirector::HandleConfirmedPossessionLoss(APawn* ReleasedPawn, AActor* PendingSource,
	const bool bPendingSourceTrackedPawn, const bool bControllerTearingDown, const bool bReleasedPawnDestroyed)
{
	APlayerController* Controller = GetOwningLocalController();
	APawn* PreviousPawn = ReleasedPawn ? ReleasedPawn : FollowPawn.Get();
	if ((IsValid(PreviousPawn) && IsValid(FollowPawn.Get()) && PreviousPawn != FollowPawn.Get())
		|| (IsValid(Controller) && !bControllerTearingDown && IsValid(Controller->GetPawn())
			&& !(bReleasedPawnDestroyed && Controller->GetPawn() == PreviousPawn)))
	{
		return;
	}

	const bool bHasValidRequest = CameraRequestOrder.Num() > 0 && IsValid(GetActiveCameraSource());
	const bool bTemporaryOwnerActive = bExternalCameraControl || bCinematicActive || bCinematicHandoffPending
		|| bCinematicEndAwaitingHandoff || ActiveFocusHandle.IsValid() || IsValid(FocusCamera) || bHasValidRequest;
	const bool bWasPawnCamera = CameraViewMode == EGKitCameraMode::Scene && bSceneCameraFromPossessedPawn;
	const bool bWasFollowPawnRig = CameraViewMode == EGKitCameraMode::Follow && IsValid(PreviousPawn)
		&& IsValid(FollowCamera) && FollowCamera->GetTarget() == PreviousPawn;
	const bool bWasCustomPawnRig = (CameraViewMode == EGKitCameraMode::CustomRig || CameraViewMode == EGKitCameraMode::ThirdPerson)
		&& IsValid(PreviousPawn)
		&& ((IsValid(CustomRigCamera) && CustomRigCamera->GetTarget() == PreviousPawn)
			|| (CameraViewMode == EGKitCameraMode::ThirdPerson && IsValid(ThirdPersonCamera)
				&& ThirdPersonCamera->GetTarget() == PreviousPawn)
			|| (CameraViewMode == EGKitCameraMode::CustomRig && CameraViewTarget.Get() == PreviousPawn));
	const UGKitCameraOperatorComponent* ActiveOperator = GetCameraOperator(GetActiveCameraSource());
	const UGKitCameraTrackingComponent* ActiveAnchor = IsValid(ActiveOperator) ? ActiveOperator->GetCameraAnchor() : nullptr;
	const bool bGenericRigTracksPawn = CameraViewMode == EGKitCameraMode::CustomRig && IsValid(PreviousPawn)
		&& IsValid(ActiveAnchor) && (ActiveAnchor->TargetActor == PreviousPawn
			|| (IsValid(ActiveAnchor->TargetComponent) && ActiveAnchor->TargetComponent->GetOwner() == PreviousPawn));
	const bool bDirectPawnView = IsValid(PreviousPawn) && CameraViewTarget.Get() == PreviousPawn;
	AActor* ActiveSource = GetActiveCameraSource();
	const bool bPendingPawnSourceStillActive = bPendingSourceTrackedPawn
		&& (!IsValid(ActiveSource) || ActiveSource == PendingSource);
	const bool bShouldClearPawnView = !bTemporaryOwnerActive
		&& (bWasPawnCamera || bWasFollowPawnRig || bWasCustomPawnRig || bGenericRigTracksPawn
			|| bDirectPawnView || bPendingPawnSourceStillActive);
	AActor* PawnBoundRuntimeSource = bShouldClearPawnView
		? (IsValid(ActiveSource) ? ActiveSource : PendingSource) : nullptr;
	bool bDestroyPawnBoundRuntimeSource = false;
	if (bShouldClearPawnView && IsValid(PawnBoundRuntimeSource) && IsValid(Controller)
		&& PawnBoundRuntimeSource->GetOwner() == Controller)
	{
		const AGKitTargetCameraActor* LegacyRig = Cast<AGKitTargetCameraActor>(PawnBoundRuntimeSource);
		const UGKitCameraOperatorComponent* SourceOperator = GetCameraOperator(PawnBoundRuntimeSource);
		const UGKitCameraTrackingComponent* SourceAnchor = IsValid(SourceOperator) ? SourceOperator->GetCameraAnchor() : nullptr;
		bDestroyPawnBoundRuntimeSource = (bPendingPawnSourceStillActive && PendingSource == PawnBoundRuntimeSource)
			|| (IsValid(PreviousPawn) && LegacyRig && LegacyRig->GetTarget() == PreviousPawn)
			|| (IsValid(PreviousPawn) && IsValid(SourceAnchor) && (SourceAnchor->TargetActor == PreviousPawn
				|| (IsValid(SourceAnchor->TargetComponent) && SourceAnchor->TargetComponent->GetOwner() == PreviousPawn)));
	}
	UE_LOG(LogGKitCameraDirectorManager, Log,
		TEXT("[PossessionLossConfirmed][Frame=%llu] Pawn=%s Mode=%d Source=%s Camera=%s ClearPawnView=%d PreserveTemporary=%d ControllerTearingDown=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(PreviousPawn), static_cast<int32>(CameraViewMode),
		*GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()), bShouldClearPawnView,
		bTemporaryOwnerActive, bControllerTearingDown);

	FollowPawn = nullptr;
	BindPossessedPawnRestart(nullptr);
	SyncCameraSync(nullptr);
	ClearBaseCamera();
	if (bShouldClearPawnView)
	{
		if (AActor* Old = CameraViewTarget.Get()) Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
		if (AActor* OldSource = AppliedViewTarget.Get()) OldSource->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset();
		CustomRigCamera = nullptr;
		if (PawnBoundRuntimeSource == ThirdPersonCamera) ThirdPersonCamera = nullptr;
		if (PawnBoundRuntimeSource == FollowCamera) FollowCamera = nullptr;
		if (PawnBoundRuntimeSource == OrbitCamera) OrbitCamera = nullptr;
		if (PawnBoundRuntimeSource == RuntimeOrbitCamera) RuntimeOrbitCamera = nullptr;
		SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		ActiveContextSource.Reset();
		ActiveContext = nullptr;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		if (!bControllerTearingDown && IsValid(Controller))
		{
			FViewTargetTransitionParams Cut;
			Cut.BlendTime = 0.0f;
			ApplyViewTarget(Controller, ++CameraRequestRevision, Cut);
			OnActiveCameraComponentChanged.Broadcast(nullptr);
			RefreshActiveCameraEvents(nullptr);
		}
		else
		{
			InvalidateViewTarget(++CameraRequestRevision);
			OnActiveCameraComponentChanged.Broadcast(nullptr);
			RefreshActiveCameraEvents(nullptr);
		}
		if (bDestroyPawnBoundRuntimeSource && IsValid(PawnBoundRuntimeSource))
		{
			for (auto It = SpawnedContextRigs.CreateIterator(); It; ++It)
			{
				if (It.Value().Rig.Get() == PawnBoundRuntimeSource) It.RemoveCurrent();
			}
			RetiringContextRigs.Remove(PawnBoundRuntimeSource);
			RetiringCustomRigCameras.Remove(Cast<AGKitTargetCameraActor>(PawnBoundRuntimeSource));
			UnregisterCameraSource(PawnBoundRuntimeSource);
			PawnBoundRuntimeSource->Destroy();
		}
	}
	OnCameraPossessionResolved.Broadcast(nullptr);
}

void AGKitCameraDirector::BindPossessedPawnRestart(APawn* Pawn)
{
	APawn* PreviousPawn = RestartObservedPawn.Get();
	if (PreviousPawn == Pawn)
	{
		return;
	}
	if (IsValid(PreviousPawn))
	{
		PreviousPawn->ReceiveRestartedDelegate.RemoveDynamic(this, &ThisClass::HandlePossessedPawnRestarted);
	}
	RestartObservedPawn = IsValid(Pawn) ? Pawn : nullptr;
	if (IsValid(Pawn))
	{
		Pawn->ReceiveRestartedDelegate.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnRestarted);
	}
}

void AGKitCameraDirector::HandlePossessedPawnRestarted(APawn* Pawn)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!IsValid(Pawn) || Pawn != RestartObservedPawn.Get() || !Controller || Controller->GetPawn() != Pawn)
	{
		return;
	}
	if (bPossessionReconcilePending) ReconcilePendingPossessionChange();
	FollowPawn = Pawn;
	bLogNextLookInput = true;
	bLogNextZoomInput = true;
	UEnhancedInputComponent* PCInput = Cast<UEnhancedInputComponent>(Controller->InputComponent);
	UGKitInputProfile* Profile = InputRouter.IsValid() ? InputRouter->GetActiveInputProfile() : nullptr;
	UE_LOG(LogGKitCameraDirectorManager, Log,
		TEXT("[PawnRestarted][BeforeRebind][Frame=%llu] Pawn=%s PawnInput=%s/%p PCInput=%s/%p Router=%s CameraInput=%d Profile=%s Look=%s Zoom=%s BoundPCInput=%s/%p HasLook=%d HasZoom=%d Source=%s Camera=%s Revision=%lld"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(Pawn->InputComponent), static_cast<const void*>(Pawn->InputComponent),
		*GetNameSafe(Controller->InputComponent), static_cast<const void*>(Controller->InputComponent), *GetNameSafe(InputRouter.Get()),
		InputRouter.IsValid() && InputRouter->IsCameraInputAvailable(), *GetNameSafe(Profile),
		*GetNameSafe(Profile ? Profile->LookAction.LoadSynchronous() : nullptr),
		*GetNameSafe(Profile ? Profile->CameraZoomAction.LoadSynchronous() : nullptr),
		*GetNameSafe(BoundInputComponent.Get()), static_cast<const void*>(BoundInputComponent.Get()), bHasLookBinding, bHasZoomBinding,
		*GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()), static_cast<long long>(CameraRequestRevision));

	// Possess on the same Pawn still runs UnPossess/ClientRestart. Reconcile after PawnClientRestart
	// has recreated its input component so camera bindings and profile mappings survive that cycle.
	if (UGKitInputRouterComponent* Router = InputRouter.Get())
	{
		Router->RefreshInputRouting();
	}
	RemoveEnhancedInputBindings();
	SyncEnhancedInputBindings();
	SyncCameraSync(Pawn);
	BroadcastCameraControlPolicy();
	UE_LOG(LogGKitCameraDirectorManager, Log,
		TEXT("[PawnRestarted][AfterRebind][Frame=%llu] Pawn=%s PawnInput=%s/%p PCInput=%s/%p EnhancedPCInput=%s/%p Router=%s CameraInput=%d Profile=%s BoundPCInput=%s/%p HasLook=%d HasZoom=%d Mode=%d Source=%s Camera=%s Revision=%lld"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(Pawn->InputComponent), static_cast<const void*>(Pawn->InputComponent),
		*GetNameSafe(Controller->InputComponent), static_cast<const void*>(Controller->InputComponent), *GetNameSafe(PCInput), static_cast<const void*>(PCInput),
		*GetNameSafe(InputRouter.Get()), InputRouter.IsValid() && InputRouter->IsCameraInputAvailable(), *GetNameSafe(Profile),
		*GetNameSafe(BoundInputComponent.Get()), static_cast<const void*>(BoundInputComponent.Get()), bHasLookBinding, bHasZoomBinding,
		static_cast<int32>(CameraViewMode), *GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()),
		static_cast<long long>(CameraRequestRevision));
}

bool AGKitCameraDirector::HasActiveTemporaryCameraRequest() const
{
	for (int32 Index = CameraRequestOrder.Num() - 1; Index >= 0; --Index)
	{
		const FGuid Handle = CameraRequestOrder[Index];
		const FGKitCameraRequestRecord* Request = CameraRequestSources.Find(Handle);
		if (Request && IsValid(Request->Context.Get()) && IsValid(Request->Source.Get())
			&& CameraRequestTargets.Contains(Handle) && CameraRequestTargets.FindRef(Handle).IsValid())
		{
			return true;
		}
	}
	return false;
}

bool AGKitCameraDirector::IsBaseCameraActivationBlocked() const
{
	return IsExternalCameraControlActive() || bCinematicActive || bCinematicHandoffPending
		|| bCinematicEndAwaitingHandoff || ActiveFocusHandle.IsValid() || IsValid(FocusCamera);
}

void AGKitCameraDirector::ClearBaseCamera()
{
	AActor* PreviousSource = BaseCameraSource.Get();
	AActor* PreviousOwnedSource = BaseCameraOwnedSource.Get();
	if (AActor* PreviousTarget = BaseCameraTarget.Get())
		PreviousTarget->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (APawn* PreviousPawn = BaseCameraPawn.Get())
		PreviousPawn->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	BaseCameraPawn.Reset();
	BaseCameraSource.Reset();
	BaseCameraOwnedSource.Reset();
	BaseCameraComponent.Reset();
	BaseCameraTarget.Reset();
	BaseCameraMode = EGKitCameraMode::None;
	BaseCameraContext = nullptr;
	BaseCameraOperatorMode = NAME_None;
	BaseCameraControlPolicy = EGKitCameraControlPolicy::FreeLook;
	bBaseCameraControlPolicyActive = false;
	bBaseCameraResolved = false;
	if (IsValid(PreviousSource)) RetireReleasedContextRigIfNeeded(PreviousSource);
	if (IsValid(PreviousOwnedSource) && PreviousOwnedSource != PreviousSource)
		RetireReleasedContextRigIfNeeded(PreviousOwnedSource);
}

void AGKitCameraDirector::CaptureCurrentViewAsBaseCamera()
{
	AActor* Source = GetActiveCameraSource();
	if (!IsValid(Source)) return;
	APlayerController* Controller = GetOwningLocalController();
	APawn* Pawn = IsValid(Controller) ? Controller->GetPawn().Get() : FollowPawn.Get();
	AActor* PreviousSource = BaseCameraSource.Get();
	AActor* PreviousOwnedSource = BaseCameraOwnedSource.Get();
	AActor* PreviousTarget = BaseCameraTarget.Get();
	APawn* PreviousPawn = BaseCameraPawn.Get();
	BaseCameraPawn = Pawn;
	BaseCameraSource = Source;
	BaseCameraComponent = GetActiveCameraComponent();
	BaseCameraTarget = IsValid(CameraViewTarget.Get()) ? CameraViewTarget.Get() : Source;
	BaseCameraMode = CameraViewMode;
	BaseCameraContext = ActiveContext;
	BaseCameraOperatorMode = GetActiveCameraMode();
	BaseCameraControlPolicy = CameraControlPolicy;
	bBaseCameraControlPolicyActive = bCameraControlPolicyActive;
	BaseCameraOwnedSource = Source == PreviousSource && PreviousOwnedSource
		? PreviousOwnedSource
		: (IsValid(Controller) && Source->GetOwner() == Controller
			&& (IsContextRigCached(Source) || Source == FollowCamera || Source == OrbitCamera
				|| Source == RuntimeOrbitCamera || Source == CustomRigCamera || Source == ThirdPersonCamera))
			? Source : nullptr;
	bBaseCameraResolved = true;
	if (IsValid(PreviousTarget) && PreviousTarget != BaseCameraTarget.Get())
		PreviousTarget->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (IsValid(PreviousPawn) && PreviousPawn != Pawn)
		PreviousPawn->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (IsValid(BaseCameraPawn.Get()))
		BaseCameraPawn->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (AActor* BaseTarget = BaseCameraTarget.Get())
		BaseTarget->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	RetiringContextRigs.Remove(Source);
	RetiringCustomRigCameras.Remove(Cast<AGKitTargetCameraActor>(Source));
	if (PreviousSource && PreviousSource != Source) RetireReleasedContextRigIfNeeded(PreviousSource);
	if (PreviousOwnedSource && PreviousOwnedSource != Source) RetireReleasedContextRigIfNeeded(PreviousOwnedSource);
}

bool AGKitCameraDirector::ResolveBaseCamera(APawn* Pawn, const bool bAllowLegacyFollowFallback)
{
	if (!IsValid(Pawn) || Pawn->GetWorld() != GetWorld())
	{
		ClearBaseCamera();
		return false;
	}

	AActor* ResolvedSource = nullptr;
	AActor* ResolvedTarget = nullptr;
	AActor* OwnedRig = nullptr;
	UCameraComponent* ResolvedCamera = nullptr;
	UGKitCameraContextDefinition* ResolvedContext = nullptr;
	EGKitCameraMode ResolvedMode = EGKitCameraMode::None;
	FName ResolvedOperatorMode = NAME_None;
	bool bResolved = false;

	UGKitCameraConfiguration* Configuration = CameraConfiguration.LoadSynchronous();
	if (IsValid(Configuration) && IsValid(Configuration->DefaultContext))
	{
		FGKitCameraContextRequestParams Params;
		Params.TargetActor = Pawn;
		if (InitializeCameraContext(Configuration->DefaultContext, Params, nullptr,
			ResolvedSource, ResolvedCamera, OwnedRig) && IsValid(ResolvedSource))
		{
			ResolvedContext = Configuration->DefaultContext;
			if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(ResolvedSource))
				ResolvedOperatorMode = Operator->GetActiveProfile();

			if (const AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(ResolvedSource))
			{
				ResolvedTarget = IsValid(TargetRig->GetTarget()) ? TargetRig->GetTarget() : ResolvedSource;
			}
			else if (const UGKitCameraOperatorComponent* Operator = GetCameraOperator(ResolvedSource))
			{
				const UGKitCameraTrackingComponent* Anchor = Operator->GetCameraAnchor();
				ResolvedTarget = IsValid(Anchor) && IsValid(Anchor->TargetActor) ? Anchor->TargetActor.Get()
					: IsValid(Anchor) && IsValid(Anchor->TargetComponent) ? Anchor->TargetComponent->GetOwner() : ResolvedSource;
			}
			else ResolvedTarget = ResolvedSource;

			ResolvedMode = Cast<AGKitTargetCameraActor>(ResolvedSource) || GetCameraOperator(ResolvedSource)
				? (Cast<AGKitThirdPersonCameraActor>(ResolvedSource) ? EGKitCameraMode::ThirdPerson : EGKitCameraMode::CustomRig)
				: EGKitCameraMode::Scene;
			if (ResolvedSource == Pawn && !IsValid(ResolvedCamera) && ResolvedMode == EGKitCameraMode::Scene)
			{
				TArray<UGKitPawnCameraSourceComponent*> PawnSources;
				Pawn->GetComponents<UGKitPawnCameraSourceComponent>(PawnSources);
				if (PawnSources.Num() == 1)
				{
					if (UCameraComponent* ExplicitPawnCamera = PawnSources[0]->GetCameraComponent(); IsValid(ExplicitPawnCamera))
						ResolvedCamera = ExplicitPawnCamera;
				}
				else if (PawnSources.Num() > 1)
				{
					UE_LOG(LogGKitCameraDirectorManager, Error,
						TEXT("Pawn %s has multiple Pawn Camera Source declarations; retaining the configured actor fallback view."), *GetNameSafe(Pawn));
				}
			}
			bResolved = true;
		}
		else if (IsValid(OwnedRig) && !IsContextRigCached(OwnedRig))
		{
			OwnedRig->Destroy();
			OwnedRig = nullptr;
		}
	}

	if (!bResolved)
	{
		TArray<UGKitPawnCameraSourceComponent*> Declarations;
		Pawn->GetComponents<UGKitPawnCameraSourceComponent>(Declarations);
		if (Declarations.Num() > 1)
		{
			UE_LOG(LogGKitCameraDirectorManager, Error,
				TEXT("Pawn %s has multiple Pawn Camera Source declarations; base camera selection is ambiguous."), *GetNameSafe(Pawn));
		}
		else if (Declarations.Num() == 1)
		{
			if (UCameraComponent* Camera = Declarations[0]->GetCameraComponent(); IsValid(Camera))
			{
				ResolvedCamera = Camera;
				ResolvedSource = Camera->GetOwner();
				ResolvedTarget = ResolvedSource;
				ResolvedMode = EGKitCameraMode::Scene;
				bResolved = IsValid(ResolvedSource);
			}
		}
		if (!bResolved && Declarations.Num() <= 1 && bAllowLegacyFollowFallback)
		{
			// The legacy Follow fallback is a last resort. Do not retarget its singleton while a
			// temporary view is using it; a later stack-empty restore can resolve it safely.
			if (GetActiveCameraSource() != FollowCamera && EnsureFollowCamera(Pawn, false))
			{
				ResolvedSource = FollowCamera;
				ResolvedCamera = IsValid(FollowCamera) ? FollowCamera->GetAuthoredCameraComponent() : nullptr;
				ResolvedTarget = Pawn;
				ResolvedMode = EGKitCameraMode::Follow;
				bResolved = IsValid(ResolvedSource) && IsValid(ResolvedCamera);
			}
		}
	}

	if (!bResolved)
	{
		ClearBaseCamera();
		BaseCameraPawn = Pawn;
		return false;
	}

	AActor* PreviousSource = BaseCameraSource.Get();
	AActor* PreviousOwnedSource = BaseCameraOwnedSource.Get();
	AActor* PreviousTarget = BaseCameraTarget.Get();
	APawn* PreviousPawn = BaseCameraPawn.Get();
	BaseCameraPawn = Pawn;
	BaseCameraSource = ResolvedSource;
	BaseCameraOwnedSource = IsValid(OwnedRig) ? OwnedRig : (ResolvedSource == FollowCamera ? ResolvedSource : nullptr);
	BaseCameraComponent = ResolvedCamera;
	BaseCameraTarget = ResolvedTarget;
	BaseCameraMode = ResolvedMode;
	BaseCameraContext = ResolvedContext;
	BaseCameraOperatorMode = ResolvedOperatorMode;
	BaseCameraControlPolicy = EGKitCameraControlPolicy::FreeLook;
	bBaseCameraControlPolicyActive = false;
	if (ResolvedMode == EGKitCameraMode::Follow)
	{
		BaseCameraControlPolicy = EGKitCameraControlPolicy::CameraFacing;
		bBaseCameraControlPolicyActive = true;
	}
	else if (ResolvedMode == EGKitCameraMode::Scene && IsValid(ResolvedCamera)
		&& ResolvedCamera->GetOwner() == Pawn && ResolvedCamera->bUsePawnControlRotation)
	{
		BaseCameraControlPolicy = EGKitCameraControlPolicy::CameraFacing;
		bBaseCameraControlPolicyActive = true;
	}
	bBaseCameraResolved = true;
	if (IsValid(PreviousTarget) && PreviousTarget != ResolvedTarget)
		PreviousTarget->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (IsValid(PreviousPawn) && PreviousPawn != Pawn)
		PreviousPawn->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	Pawn->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	if (AActor* BaseTarget = BaseCameraTarget.Get())
		BaseTarget->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleBaseCameraTargetEndPlay);
	RetiringContextRigs.Remove(ResolvedSource);
	RetiringCustomRigCameras.Remove(Cast<AGKitTargetCameraActor>(ResolvedSource));
	if (PreviousSource && PreviousSource != ResolvedSource) RetireReleasedContextRigIfNeeded(PreviousSource);
	if (PreviousOwnedSource && PreviousOwnedSource != ResolvedSource)
		RetireReleasedContextRigIfNeeded(PreviousOwnedSource);
	return true;
}

bool AGKitCameraDirector::ActivateBaseCamera(const FViewTargetTransitionParams& Transition)
{
	AActor* Source = BaseCameraSource.Get();
	AActor* Target = BaseCameraTarget.Get();
	UCameraComponent* Camera = BaseCameraComponent.Get();
	if (!IsValid(Source) || !IsValid(Target)
		|| (IsValid(Camera) && Camera->GetOwner() != Source)) return false;

	const bool bSameSource = GetActiveCameraSource() == Source;
	const float LocalProfileBlend = bSameSource ? FMath::Max(0.0f, Transition.BlendTime) : 0.0f;
	if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(Source))
	{
		if (!BaseCameraOperatorMode.IsNone() && Operator->GetActiveProfile() != BaseCameraOperatorMode
			&& !Operator->SetActiveProfile(BaseCameraOperatorMode, LocalProfileBlend)) return false;
	}

	if (IsValid(BaseCameraContext))
	{
		return ApplyContextSelection(BaseCameraContext, Source, Camera, Transition, false, NAME_None);
	}

	RetireActiveContextRigIfNeeded(Source);
	if (AActor* Old = CameraViewTarget.Get(); Old && Old != Target)
		Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewTarget = Target;
	ActiveContextSource = (BaseCameraMode == EGKitCameraMode::CustomRig || BaseCameraMode == EGKitCameraMode::ThirdPerson)
		? Source : nullptr;
	CameraViewMode = BaseCameraMode;
	ActiveContext = nullptr;
	SceneCameraSource = BaseCameraMode == EGKitCameraMode::Scene ? Camera : nullptr;
	bSceneCameraFromPossessedPawn = IsCameraSourceTrackingPawn(Source, BaseCameraPawn.Get())
		|| (IsValid(Camera) && Camera->GetOwner() == BaseCameraPawn.Get());
	CustomRigCamera = Cast<AGKitTargetCameraActor>(Source);
	ThirdPersonCamera = Cast<AGKitThirdPersonCameraActor>(Source);
	if (AGKitTargetCameraActor* TargetRig = Cast<AGKitTargetCameraActor>(Source))
	{
		if (BaseCameraMode == EGKitCameraMode::Follow) FollowCamera = TargetRig;
		else if (BaseCameraMode == EGKitCameraMode::Orbit) OrbitCamera = TargetRig;
	}
	if (UGKitCameraOperatorComponent* Operator = GetCameraOperator(Source))
	{
		bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
		if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
		SynchronizeControlRotationFromOperator(Operator);
	}
	else
	{
		bCameraControlPolicyActive = bBaseCameraControlPolicyActive;
		CameraControlPolicy = BaseCameraControlPolicy;
	}

	if (!RegisterCameraSource(Source, Camera)) return false;
	Source->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	return ApplyCameraViewRequest(&Transition);
}

bool AGKitCameraDirector::ApplySafeCameraFallback(const FViewTargetTransitionParams& Transition)
{
	APlayerController* Controller = GetOwningLocalController();
	if (!IsValid(Controller)) return false;
	RetireActiveContextRigIfNeeded(Controller);
	if (AActor* Old = CameraViewTarget.Get(); IsValid(Old) && Old != Controller)
		Old->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	CameraViewMode = EGKitCameraMode::None;
	CameraViewTarget = Controller;
	ActiveContextSource.Reset();
	ActiveContext = nullptr;
	SceneCameraSource.Reset();
	CustomRigCamera = nullptr;
	ThirdPersonCamera = nullptr;
	bSceneCameraFromPossessedPawn = false;
	bCameraControlPolicyActive = false;
	return ApplyCameraViewRequest(&Transition);
}

void AGKitCameraDirector::SelectStartupCamera(APawn* Pawn, const bool bAllowDuringPossessionFollowingRequest)
{
	if (!IsValid(Pawn))
	{
		ClearBaseCamera();
		if (!HasActiveTemporaryCameraRequest() && !IsBaseCameraActivationBlocked())
			ApplySafeCameraFallback(GetDefaultViewTransition());
		return;
	}

	const bool bResolvedForPawn = bBaseCameraResolved && !BaseCameraPawn.IsStale()
		&& BaseCameraPawn.Get() == Pawn && IsValid(BaseCameraSource.Get())
		&& IsValid(BaseCameraTarget.Get()) && !BaseCameraComponent.IsStale()
		&& (!BaseCameraComponent.IsValid() || BaseCameraComponent->GetOwner() == BaseCameraSource.Get());
	if (!bResolvedForPawn) ResolveBaseCamera(Pawn, !HasActiveTemporaryCameraRequest());
	if (IsBaseCameraActivationBlocked()
		|| (HasActiveTemporaryCameraRequest() && !bAllowDuringPossessionFollowingRequest)) return;

	if (!bBaseCameraResolved || !IsValid(BaseCameraSource.Get()))
	{
		ClearBaseCamera();
		ApplySafeCameraFallback(GetDefaultViewTransition());
		return;
	}
	if (!ActivateBaseCamera(GetDefaultViewTransition())) ApplySafeCameraFallback(GetDefaultViewTransition());
}

void AGKitCameraDirector::HandleBaseCameraTargetEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (BaseCameraTarget.Get() != Actor && BaseCameraPawn.Get() != Actor) return;
	const bool bActiveSourceWillNotifySeparately = GetActiveCameraSource() == Actor || AppliedViewTarget.Get() == Actor;
	ClearBaseCamera();
	if (bActiveSourceWillNotifySeparately || HasActiveTemporaryCameraRequest() || IsBaseCameraActivationBlocked()) return;

	APlayerController* Controller = GetOwningLocalController();
	APawn* CurrentPawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
	if (IsValid(CurrentPawn) && CurrentPawn != Actor)
		SelectStartupCamera(CurrentPawn);
	else
		ApplySafeCameraFallback(GetDefaultViewTransition());
}

void AGKitCameraDirector::HandleWorldReadinessRequested(UWorld* World)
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

void AGKitCameraDirector::HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	APawn* EndingPawn = Cast<APawn>(Actor);
	if (bPossessionReconcilePending && EndingPawn && PendingReleasedPawn.HasSameIndexAndSerialNumber(
		TWeakObjectPtr<APawn>(EndingPawn)))
	{
		// Resolve a destroyed/unloaded old Pawn before its target callback clears the logical camera source.
		ReconcilePendingPossessionChange(false, Cast<APawn>(Actor));
	}
	TArray<FString> ExpiredRigKeys;
	for (const TPair<FString, FGKitSpawnedContextRigCacheEntry>& Entry : SpawnedContextRigs)
	{
		AActor* Rig = Entry.Value.Rig.Get();
		const AGKitTargetCameraActor* LegacyRig = Cast<AGKitTargetCameraActor>(Rig);
		UGKitCameraOperatorComponent* Operator = GetCameraOperator(Rig);
		const bool bTracksActor = (LegacyRig && LegacyRig->GetTarget() == Actor)
			|| (Operator && Operator->GetCameraAnchor()
				&& (Operator->GetCameraAnchor()->TargetActor == Actor
					|| (Operator->GetCameraAnchor()->TargetComponent && Operator->GetCameraAnchor()->TargetComponent->GetOwner() == Actor)));
		if (!IsValid(Rig) || Rig == Actor || bTracksActor)
		{
			ExpiredRigKeys.Add(Entry.Key);
			if (IsValid(Rig) && Rig != GetActiveCameraSource() && Rig->GetOwner() == GetOwningLocalController())
			{
				RetiringContextRigs.AddUnique(Rig);
			}
		}
	}
	for (const FString& Key : ExpiredRigKeys) SpawnedContextRigs.Remove(Key);

	bool bRemovedActiveRequest = false;
	for (int32 Index = CameraRequestOrder.Num() - 1; Index >= 0; --Index)
	{
		const FGuid Handle = CameraRequestOrder[Index];
		const FGKitCameraRequestRecord* SourceEntry = CameraRequestSources.Find(Handle);
		const bool bMatchesSource = SourceEntry && SourceEntry->Source.Get() == Actor;
		const bool bMatchesTarget = CameraRequestTargets.FindRef(Handle).Get() == Actor;
		if (!bMatchesSource && !bMatchesTarget) continue;
		bRemovedActiveRequest |= Index == CameraRequestOrder.Num() - 1;
		CameraRequestOrder.RemoveAt(Index);
		CameraRequestSources.Remove(Handle);
		CameraRequestTargets.Remove(Handle);
		CameraRequestModes.Remove(Handle);
		CameraRequestOperatorModes.Remove(Handle);
	}
	if (bRemovedActiveRequest)
	{
		while (CameraRequestOrder.Num() > 0)
		{
			if (ActivateCameraRequest(CameraRequestOrder.Last(), GetDefaultViewTransition())) return;
			const FGuid InvalidHandle = CameraRequestOrder.Pop();
			CameraRequestSources.Remove(InvalidHandle);
			CameraRequestTargets.Remove(InvalidHandle);
			CameraRequestModes.Remove(InvalidHandle);
			CameraRequestOperatorModes.Remove(InvalidHandle);
		}
		RestoreBaseCameraRequest(GetDefaultViewTransition());
		return;
	}

	if (Actor == FocusViewTarget.Get())
	{
		if (ActiveFocusHandle.IsValid()) RestoreCameraTarget(ActiveFocusHandle, GetDefaultViewTransition());
		return;
	}
	if (Actor == FocusCamera.Get())
	{
		if (ActiveFocusHandle.IsValid()) RestoreCameraTarget(ActiveFocusHandle, GetDefaultViewTransition());
		else CleanupRetiringFocusCamera();
		return;
	}
	if (Actor == AppliedViewTarget.Get())
	{
		RetireCustomRigIfReplaced(nullptr);
		if (CustomRigCamera == Actor) CustomRigCamera = nullptr;
		if (ActiveContextSource == Actor) ActiveContextSource.Reset();
		if (ThirdPersonCamera == Actor) ThirdPersonCamera = nullptr;
		if (FollowCamera == Actor) FollowCamera = nullptr;
		if (OrbitCamera == Actor) OrbitCamera = nullptr;
		if (RuntimeOrbitCamera == Actor) RuntimeOrbitCamera = nullptr;
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset();
		SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		OnActiveCameraComponentChanged.Broadcast(nullptr);
		if (IsValid(FollowPawn.Get())) SelectStartupCamera(FollowPawn.Get());
		else ApplyCameraViewRequest();
		return;
	}
	if (Actor == CameraViewTarget.Get())
	{
		RetireCustomRigIfReplaced(nullptr);
		CameraViewMode = EGKitCameraMode::None;
		CameraViewTarget.Reset(); SceneCameraSource.Reset();
		bSceneCameraFromPossessedPawn = false;
		AppliedViewTarget.Reset();
		AppliedCameraComponent.Reset();
		OnActiveCameraComponentChanged.Broadcast(nullptr);
		ApplyCameraViewRequest();
	}
}

void AGKitCameraDirector::HandleLookAction(const FInputActionValue& Value)
{
	if (bLogNextLookInput)
	{
		bLogNextLookInput = false;
		const APlayerController* Controller = GetOwningLocalController();
		const FRotator ControlRotation = Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator;
		UE_LOG(LogGKitCameraDirectorManager, Log,
			TEXT("[CameraLookAction][Frame=%llu] ValueType=%d Axis=%s CameraInput=%d Mode=%d Source=%s Camera=%s ControlRotation=%s"),
			static_cast<unsigned long long>(GFrameCounter), static_cast<int32>(Value.GetValueType()),
			Value.GetValueType() == EInputActionValueType::Axis2D ? *Value.Get<FVector2D>().ToString() : TEXT("n/a"),
			InputRouter.IsValid() && InputRouter->IsCameraInputAvailable(), static_cast<int32>(CameraViewMode),
			*GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()),
			*ControlRotation.ToString());
	}
	if (Value.GetValueType() == EInputActionValueType::Axis2D) HandleLookInput(Value.Get<FVector2D>());
}

void AGKitCameraDirector::HandleLookInput(const FVector2D Axis)
{
	if (!InputRouter.IsValid() || !InputRouter->IsCameraInputAvailable() || Axis.ContainsNaN()) return;
	if (CameraViewMode == EGKitCameraMode::ThirdPerson)
	{
		APlayerController* Controller = GetOwningLocalController();
		AGKitThirdPersonCameraActor* Camera = Cast<AGKitThirdPersonCameraActor>(GetActiveTargetCamera());
		if (!Controller || !IsValid(Camera)) return;

		bool bMouseDelta = true;
		if (ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer())
		{
			if (const UCommonInputSubsystem* CommonInput = LocalPlayer->GetSubsystem<UCommonInputSubsystem>())
			{
				bMouseDelta = CommonInput->GetCurrentInputType() == ECommonInputType::MouseAndKeyboard;
			}
		}
		const float DeltaSeconds = GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
		const float InputScale = bMouseDelta ? MouseLookDegreesPerInputUnit : GamepadLookDegreesPerSecond * DeltaSeconds;
		Camera->ApplyLookRotationDelta(Axis.X * InputScale * Controller->GetDeprecatedInputYawScale(),
			Axis.Y * InputScale * Controller->GetDeprecatedInputPitchScale());
		const UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
		const EGKitCameraControlRotationSyncPolicy SyncPolicy = IsValid(Operator)
			? Operator->GetControlRotationSyncPolicy() : EGKitCameraControlRotationSyncPolicy::CameraLook;
		ApplyControlRotationSync(SyncPolicy, Camera->GetCameraRotation());
		BroadcastCameraControlPolicy();
		return;
	}
	if (CameraViewMode == EGKitCameraMode::CustomRig)
	{
		UGKitCameraOperatorComponent* Operator = GetCameraOperator(GetActiveCameraSource());
		if (!IsValid(Operator))
		{
			if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddOrbitInput(Axis);
			return;
		}
		APlayerController* Controller = GetOwningLocalController();
		if (!Controller) return;
		bool bMouseDelta = true;
		if (ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer())
		{
			if (const UCommonInputSubsystem* CommonInput = LocalPlayer->GetSubsystem<UCommonInputSubsystem>())
			{
				bMouseDelta = CommonInput->GetCurrentInputType() == ECommonInputType::MouseAndKeyboard;
			}
		}
		const float DeltaSeconds = GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
		const float InputScale = bMouseDelta ? MouseLookDegreesPerInputUnit : GamepadLookDegreesPerSecond * DeltaSeconds;
		Operator->AddLookInput(FVector2D(
			Axis.X * InputScale * Controller->GetDeprecatedInputYawScale(),
			Axis.Y * InputScale * Controller->GetDeprecatedInputPitchScale()));
		SynchronizeControlRotationFromOperator(Operator);
		bCameraControlPolicyActive = Operator->IsRequestedControlPolicyEnabled();
		if (bCameraControlPolicyActive) CameraControlPolicy = Operator->GetRequestedPawnRotationIntent();
		BroadcastCameraControlPolicy();
		return;
	}
	if (CameraViewMode == EGKitCameraMode::Orbit || CameraViewMode == EGKitCameraMode::CustomRig)
	{
		if (AGKitTargetCameraActor* Camera = GetActiveTargetCamera()) Camera->AddOrbitInput(Axis);
		return;
	}
	if (CameraViewMode == EGKitCameraMode::Follow)
	{
		APlayerController* Controller = GetOwningLocalController();
		const float DeltaSeconds = GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
		bool bMouseDelta = true;
		if (Controller)
		{
			if (ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer())
			{
				if (const UCommonInputSubsystem* CommonInput = LocalPlayer->GetSubsystem<UCommonInputSubsystem>())
				{
					bMouseDelta = CommonInput->GetCurrentInputType() == ECommonInputType::MouseAndKeyboard;
				}
			}
		}
		ApplyLookInputToControlRotation(Controller, Axis, bMouseDelta, DeltaSeconds);
		BroadcastCameraControlPolicy();
		return;
	}
	if (CameraViewMode != EGKitCameraMode::Scene) return;
	UCameraComponent* Camera = GetActiveCameraComponent();
	APlayerController* Controller = GetOwningLocalController();
	if (!IsValid(Camera) || !Camera->bUsePawnControlRotation || !Controller
		|| Camera->GetOwner() != Controller->GetPawn()) return;
	bool bMouseDelta = true;
	if (ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer())
	{
		if (const UCommonInputSubsystem* CommonInput = LocalPlayer->GetSubsystem<UCommonInputSubsystem>())
		{
			bMouseDelta = CommonInput->GetCurrentInputType() == ECommonInputType::MouseAndKeyboard;
		}
	}
	const float DeltaSeconds = GetWorld() ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
	ApplyLookInputToControlRotation(Controller, Axis, bMouseDelta, DeltaSeconds);
	BroadcastCameraControlPolicy();
}

void AGKitCameraDirector::ApplyLookInputToControlRotation(APlayerController* Controller,
	const FVector2D Axis, const bool bMouseDelta, const float DeltaSeconds)
{
	if (!IsValid(Controller)) return;
	const float InputScale = bMouseDelta ? MouseLookDegreesPerInputUnit : GamepadLookDegreesPerSecond * FMath::Max(0.0f, DeltaSeconds);
	FRotator Rotation = Controller->GetControlRotation();
	Rotation.Yaw += Axis.X * InputScale * Controller->GetDeprecatedInputYawScale();
	Rotation.Pitch += Axis.Y * InputScale * Controller->GetDeprecatedInputPitchScale();
	// Follow/Pawn-camera Look input directly owns ControlRotation; this is input routing, not camera sync.
	Controller->SetControlRotation(Rotation);
}

void AGKitCameraDirector::HandleZoomAction(const FInputActionValue& Value)
{
	if (bLogNextZoomInput)
	{
		bLogNextZoomInput = false;
		UE_LOG(LogGKitCameraDirectorManager, Log,
			TEXT("[CameraZoomAction][Frame=%llu] Value=%f CameraInput=%d Mode=%d Source=%s Camera=%s"),
			static_cast<unsigned long long>(GFrameCounter), Value.Get<float>(),
			InputRouter.IsValid() && InputRouter->IsCameraInputAvailable(), static_cast<int32>(CameraViewMode),
			*GetNameSafe(GetActiveCameraSource()), *GetNameSafe(GetActiveCameraComponent()));
	}
	AddCameraZoomInput(Value.Get<float>());
}

void AGKitCameraDirector::HandleCinematicSkipAction(const FInputActionValue&)
{
	SkipCinematic();
}
