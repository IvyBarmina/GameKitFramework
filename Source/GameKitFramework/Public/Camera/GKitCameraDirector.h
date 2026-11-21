#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Containers/Ticker.h"
#include "Camera/GKitCameraTypes.h"
#include "Camera/GKitCameraConfiguration.h"
#include "GKitCameraDirector.generated.h"

class ALevelSequenceActor;
class APawn;
class UCameraComponent;
class UEnhancedInputComponent;
class UInputAction;
class UGKitInputRouterComponent;
class UGKitApplicationSubsystem;
class AGKitTargetCameraActor;
class AGKitThirdPersonCameraActor;
class AGKitCameraRigActor;
class UGKitCameraOperatorComponent;
class UGKitCameraSyncComponent;
class USceneComponent;
class UMovieSceneSequencePlayer;
class UGKitUIFlowSubsystem;
class UGKitPawnCameraSourceComponent;
struct FInputActionValue;
struct FGKitPawnCameraContextOverride;

struct FGKitSpawnedContextRigCacheEntry
{
	TWeakObjectPtr<AActor> Rig;
	double LastUsedSeconds = 0.0;
	double IdleSinceSeconds = -1.0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitDirectorCameraComponentChanged, UCameraComponent*, CameraComponent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGKitActiveCameraSourceChanged, AActor*, Source, UCameraComponent*, Camera, UGKitCameraContextDefinition*, Context);
DECLARE_MULTICAST_DELEGATE_OneParam(FGKitCameraPossessionResolved, APawn*);

USTRUCT()
struct FGKitCameraRequestRecord
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UGKitCameraContextDefinition> Context = nullptr;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Source;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraContextRequestParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	TObjectPtr<AActor> ExplicitSource = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	TObjectPtr<UCameraComponent> ExplicitCamera = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	TObjectPtr<USceneComponent> TargetComponent = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	FName InitialModeOverride = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context")
	bool bOverrideTransition = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Context", meta=(EditCondition="bOverrideTransition"))
	FViewTargetTransitionParams Transition;
};

/** Sole local-player owner of camera requests, ViewTarget montage, readiness and camera input routing. */
UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitCameraDirector : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AGKitCameraDirector(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Configuration", ToolTip="Registry containing the default and requestable Camera Context assets."))
	TSoftObjectPtr<UGKitCameraConfiguration> CameraConfiguration;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Default Blend Time", ClampMin="0.0", Units="s"))
	float DefaultBlendTime = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Blend Function"))
	TEnumAsByte<EViewTargetBlendFunction> DefaultBlendFunction = VTBlend_Cubic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Blend Exponent", ClampMin="0.0"))
	float DefaultBlendExponent = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Lock Outgoing"))
	bool bDefaultLockOutgoing = false;

	bool SetSceneCamera(UCameraComponent* Camera);
	bool SetSceneCameraWithTransition(UCameraComponent* Camera, const FViewTargetTransitionParams& Transition);
	bool FollowActor(AActor* TargetActor, const FViewTargetTransitionParams& Transition);
	bool SetOrbitCamera(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera = nullptr);
	bool SetOrbitCameraWithTransition(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests")
	bool RequestCameraRig(TSubclassOf<AGKitTargetCameraActor> CameraRigClass, AActor* TargetActor, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests")
	bool ActivateThirdPersonCamera(TSubclassOf<AGKitThirdPersonCameraActor> ThirdPersonRigClass, AActor* TargetActor,
		const FViewTargetTransitionParams& Transition, USceneComponent* TargetPivotComponent = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests")
	bool SwitchThirdPersonPerspective(bool bThirdPerson, TSubclassOf<AGKitTargetCameraActor> ThirdPersonRigClass,
		UCameraComponent* FirstPersonCamera, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests")
	bool RequestCameraActor(AActor* CameraActor, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Context")
	FGuid RequestCameraContext(UGKitCameraContextDefinition* Context, const FGKitCameraContextRequestParams& Params);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Context")
	bool ReleaseCameraRequest(FGuid Handle);
	bool ReleaseCameraRequestWithTransition(FGuid Handle, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Context")
	UGKitCameraContextDefinition* GetActiveCameraContext() const { return ActiveContext.Get(); }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	bool SetActiveCameraMode(FName ModeId, float BlendSeconds = 0.35f);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FName GetActiveCameraMode() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	EGKitCameraMode GetCurrentCameraMode() const { return CameraViewMode; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	AActor* GetCurrentCameraTarget() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	AActor* GetActiveCameraSource() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	UCameraComponent* GetActiveCameraComponent() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	bool GetPlayerViewpoint(FVector& Location, FRotator& Rotation) const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Control")
	void SetCameraControlPolicy(EGKitCameraControlPolicy Policy);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Control")
	EGKitCameraControlPolicy GetCameraControlPolicy() const { return CameraControlPolicy; }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Control")
	bool HasActiveCameraControlPolicy() const { return bCameraControlPolicyActive; }
	FRotator GetCameraControlViewRotation() const;
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Control")
	bool GetActivePawnRotationPolicy(FGKitCameraPawnRotationPolicy& Policy) const;
	float GetActivePawnRotationInterpolationSpeed() const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Control")
	bool SetThirdPersonStance(EGKitThirdPersonStance Stance, float BlendSpeed = -1.0f);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	bool SetActiveCameraProfile(FName ProfileId, float BlendTime = 0.35f);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FName GetActiveCameraProfile() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Control")
	bool GetCameraRelativeMovementBasis(FVector& Forward, FVector& Right) const;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Control")
	FGKitCameraControlPolicyChanged OnCameraControlPolicyChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitDirectorCameraComponentChanged OnActiveCameraComponentChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitActiveCameraSourceChanged OnActiveCameraSourceChanged;
	/** Native notification after a pending Possession transition is confirmed; same-Pawn restarts do not broadcast. */
	FGKitCameraPossessionResolved OnCameraPossessionResolved;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	bool SnapCameraToTarget(const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Orbit")
	void AddOrbitInput(FVector2D Axis);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Orbit")
	void AddCameraZoomInput(float Axis);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Readiness")
	bool IsCameraReady() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Readiness")
	bool IsCameraTransitionComplete() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Readiness")
	FString GetCameraReadinessDiagnostic() const;

	bool MoveCameraRigToActor(AActor* TargetActor, float ZoomDistance, const FViewTargetTransitionParams& Transition,
		const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid);
	bool MoveCameraRigToLocation(FVector WorldLocation, float ZoomDistance, const FViewTargetTransitionParams& Transition,
		const FGKitTemporaryCameraPolicy& Policy, FGuid& OutTemporaryCameraGuid);
	bool RestoreCameraTarget(FGuid TemporaryCameraGuid, const FViewTargetTransitionParams& Transition);
	bool PlayCinematic(ALevelSequenceActor* SequenceActor, const FGKitCinematicInputPolicy& InputPolicy);
	bool StopCinematic();
	bool SkipCinematic();

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic")
	FGKitCinematicEnded OnCinematicEnded;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void ApplyViewTarget(AActor* Source, int64 Revision, const FViewTargetTransitionParams& Transition);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	bool RegisterCameraSource(AActor* SourceActor, UCameraComponent* CameraComponent = nullptr);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	bool UnregisterCameraSource(AActor* SourceActor);
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraSourceRegistered(AActor* SourceActor) const;
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void BeginExternalCameraControl(int64 Revision);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void InvalidateViewTarget(int64 Revision);
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraViewReady(int64 Revision) const;
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraRevisionTransitionComplete(int64 Revision) const;
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsExternalCameraControlActive() const { return bExternalCameraControl; }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	FString GetReadinessDiagnostic(int64 Revision) const;

protected:
	virtual void InitializeFor(APlayerController* PC) override;
	virtual void BeginPlay() override;
	virtual void DoUpdateCamera(float DeltaTime) override;
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UCameraComponent>> RegisteredCameraSources;
	TWeakObjectPtr<AActor> ExpectedViewTarget;
	bool bWarnedAutoManageActiveCameraTarget = false;
	int64 ExpectedRevision = INDEX_NONE;
	int64 EvaluatedRevision = INDEX_NONE;
	bool bExternalCameraControl = false;
	bool bHasValidPOV = false;

	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TWeakObjectPtr<UGKitApplicationSubsystem> ApplicationSubsystem;
	TWeakObjectPtr<UGKitUIFlowSubsystem> UIFlow;
	TWeakObjectPtr<APawn> FollowPawn;
	TWeakObjectPtr<AActor> CameraViewTarget;
	TWeakObjectPtr<AActor> ActiveContextSource;
	TWeakObjectPtr<AActor> AppliedViewTarget;
	TWeakObjectPtr<UCameraComponent> AppliedCameraComponent;
	TWeakObjectPtr<UCameraComponent> SceneCameraSource;
	bool bSceneCameraFromPossessedPawn = false;
	TWeakObjectPtr<AActor> FocusViewTarget;
	TWeakObjectPtr<ALevelSequenceActor> ActiveCinematicActor;
	TWeakObjectPtr<UMovieSceneSequencePlayer> ActiveCinematicPlayer;

	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> FollowCamera = nullptr;
	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> OrbitCamera = nullptr;
	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> RuntimeOrbitCamera = nullptr;
	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> FocusCamera = nullptr;
	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> RetiringFocusCamera = nullptr;
	UPROPERTY(Transient) TObjectPtr<AGKitTargetCameraActor> CustomRigCamera = nullptr;
	UPROPERTY(Transient) TArray<TObjectPtr<AGKitTargetCameraActor>> RetiringCustomRigCameras;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> RetiringContextRigs;
	UPROPERTY(Transient) TObjectPtr<AGKitThirdPersonCameraActor> ThirdPersonCamera = nullptr;

	TWeakObjectPtr<UEnhancedInputComponent> BoundInputComponent;
	TWeakObjectPtr<UInputAction> BoundLookAction;
	TWeakObjectPtr<UInputAction> BoundZoomAction;
	TWeakObjectPtr<UInputAction> BoundCinematicSkipAction;
	uint32 LookBindingHandle = 0;
	uint32 ZoomBindingHandle = 0;
	uint32 CinematicSkipBindingHandle = 0;
	bool bHasLookBinding = false;
	bool bHasZoomBinding = false;
	bool bHasCinematicSkipBinding = false;
	bool bLogNextLookInput = false;
	bool bLogNextZoomInput = false;
	bool bPossessionReconcilePending = false;
	FTSTicker::FDelegateHandle PendingPossessionTickerHandle;
	EGKitCameraControlPolicy CameraControlPolicy = EGKitCameraControlPolicy::FreeLook;
	EGKitCameraMode CameraViewMode = EGKitCameraMode::None;
	int64 CameraRequestRevision = 0;
	FGuid ActiveFocusHandle;
	FGuid FocusPolicyOwner;
	FGuid CinematicPolicyOwner;
	FGuid HandoffPolicyOwner;
	FGKitTemporaryCameraPolicy FocusPresentationPolicy;
	FGKitCinematicInputPolicy CinematicPolicy;
	EGKitCinematicEndReason PendingCinematicEndReason = EGKitCinematicEndReason::Cancelled;
	bool bFocusHandoffPending = false;
	bool bCinematicActive = false;
	bool bCinematicHandoffPending = false;
	bool bCinematicEndAwaitingHandoff = false;
	bool bBaseCameraHandoffPending = false;
	bool bCameraReadinessRequested = false;
	bool bOwnsHiddenGameplayHUD = false;
	TWeakObjectPtr<UWorld> CameraReadinessWorld;
	UPROPERTY(Transient)
	TObjectPtr<UGKitCameraContextDefinition> ActiveContext = nullptr;
	UPROPERTY(Transient)
	TMap<FGuid, FGKitCameraRequestRecord> CameraRequestSources;
	TMap<FGuid, TWeakObjectPtr<AActor>> CameraRequestTargets;
	TMap<FGuid, EGKitCameraMode> CameraRequestModes;
	TMap<FGuid, FName> CameraRequestOperatorModes;
	TArray<FGuid> CameraRequestOrder;
	TMap<FString, FGKitSpawnedContextRigCacheEntry> SpawnedContextRigs;
	/** Base camera is resolved from the current Pawn independently of temporary Context requests. */
	TWeakObjectPtr<APawn> BaseCameraPawn;
	TWeakObjectPtr<AActor> BaseCameraSource;
	TWeakObjectPtr<AActor> BaseCameraOwnedSource;
	TWeakObjectPtr<UCameraComponent> BaseCameraComponent;
	TWeakObjectPtr<AActor> BaseCameraTarget;
	EGKitCameraMode BaseCameraMode = EGKitCameraMode::None;
	UPROPERTY(Transient)
	TObjectPtr<UGKitCameraContextDefinition> BaseCameraContext = nullptr;
	FName BaseCameraOperatorMode = NAME_None;
	EGKitCameraControlPolicy BaseCameraControlPolicy = EGKitCameraControlPolicy::FreeLook;
	bool bBaseCameraControlPolicyActive = false;
	bool bBaseCameraResolved = false;
	TWeakObjectPtr<UGKitCameraSyncComponent> ActiveCameraSync;
	TWeakObjectPtr<APawn> CameraSyncPawn;
	TWeakObjectPtr<APawn> RestartObservedPawn;
	TWeakObjectPtr<APawn> PendingReleasedPawn;
	TWeakObjectPtr<AActor> PendingCameraSource;
	TWeakObjectPtr<APlayerController> PendingPossessionController;
	bool bPendingCameraSourceTrackedPawn = false;
	TWeakObjectPtr<AActor> LastBroadcastSource;
	TWeakObjectPtr<UCameraComponent> LastBroadcastCamera;
	TWeakObjectPtr<UGKitCameraContextDefinition> LastBroadcastContext;
	bool bCameraControlPolicyActive = false;
	double NextRuntimeRigCachePruneSeconds = 0.0;

	float MouseLookDegreesPerInputUnit = 0.12f;
	float GamepadLookDegreesPerSecond = 180.0f;
	bool bRequireCameraForGameplayReadiness = true;

	APlayerController* GetOwningLocalController() const;
	bool ApplyCameraViewRequest(const FViewTargetTransitionParams* TransitionOverride = nullptr);
	bool EnsureFollowCamera(AActor* TargetActor, bool bUseActiveContext = true);
	void RetireCustomRigIfReplaced(AActor* NewSource);
	AGKitTargetCameraActor* GetActiveTargetCamera() const;
	bool CreateTemporaryCameraView(AActor* TargetActor, const FVector* WorldLocation, float ZoomDistance,
		const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid);
	void ReleaseTemporaryCameraTarget(bool bHoldPolicyUntilHandoff);
	void ApplyPresentationPolicy(const FGuid& PolicyOwner, bool bBlockGameplayInput, bool bBlockUIInput, bool bHideHUD);
	void ClearPresentationPolicy(const FGuid& PolicyOwner, bool bHideHUD);
	void SyncEnhancedInputBindings();
	void RemoveEnhancedInputBindings();
	void SelectStartupCamera(APawn* Pawn, bool bAllowDuringPossessionFollowingRequest = false);
	bool ResolveBaseCamera(APawn* Pawn, bool bAllowLegacyFollowFallback);
	bool ActivateBaseCamera(const FViewTargetTransitionParams& Transition);
	void CaptureCurrentViewAsBaseCamera();
	void ClearBaseCamera();
	bool HasActiveTemporaryCameraRequest() const;
	bool IsBaseCameraActivationBlocked() const;
	bool ApplySafeCameraFallback(const FViewTargetTransitionParams& Transition);
	void BroadcastCameraControlPolicy();
	void ApplyControlRotationSync(EGKitCameraControlRotationSyncPolicy Policy, const FRotator& LogicalLookRotation);
	void SynchronizeControlRotationFromOperator(const UGKitCameraOperatorComponent* Operator);
	void ApplyLookInputToControlRotation(APlayerController* Controller, FVector2D Axis, bool bMouseDelta, float DeltaSeconds);
	bool InitializeCameraContext(UGKitCameraContextDefinition* Context, const FGKitCameraContextRequestParams& Params,
		const FViewTargetTransitionParams* TransitionOverride, AActor*& OutSource, UCameraComponent*& OutCamera,
		AActor*& OutOwnedRig);
	UGKitCameraContextDefinition* FindContext(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const;
	const FGKitPawnCameraContextOverride* FindPawnContextOverride(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const;
	void SyncCameraSync(APawn* Pawn);
	void BindPossessedPawnRestart(APawn* Pawn);
	void SchedulePendingPossessionReconciliation();
	void ClearPendingPossessionReconciliation();
	void ReconcilePendingPossessionChange(bool bControllerTearingDown = false, APawn* DestroyedPawn = nullptr);
	void HandleConfirmedPossessionLoss(APawn* ReleasedPawn, AActor* PendingSource,
		bool bPendingSourceTrackedPawn, bool bControllerTearingDown, bool bReleasedPawnDestroyed);
	void ApplyPossessedPawnChange(APawn* NewPawn);
	bool HandlePendingPossessionTicker(float DeltaTime);
	void RefreshActiveCameraEvents(UGKitCameraContextDefinition* Context);
	bool ApplyContextSelection(UGKitCameraContextDefinition* Context, AActor* Source, UCameraComponent* Camera,
		const FViewTargetTransitionParams& Transition, bool bApplyMode, FName ModeId);
	bool IsContextRigCached(const AActor* Rig) const;
	bool IsContextRigInUse(const AActor* Rig) const;
	void PruneSpawnedContextRigCache();
	void RetireActiveContextRigIfNeeded(AActor* NewSource);
	void RetireReleasedContextRigIfNeeded(AActor* ReleasedSource);
	bool ActivateCameraRequest(FGuid Handle, const FViewTargetTransitionParams& Transition);
	bool RestoreBaseCameraRequest(const FViewTargetTransitionParams& Transition);
	void PrepareCameraActor(AActor* Actor, float DeltaTime);
	void UpdateCameraRuntime(float DeltaTime);
	FViewTargetTransitionParams GetDefaultViewTransition() const;

	UFUNCTION() void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION() void HandlePossessedPawnRestarted(APawn* Pawn);
	UFUNCTION() void HandlePendingPossessionControllerEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	UFUNCTION() void HandleWorldReadinessRequested(UWorld* World);
	UFUNCTION() void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	UFUNCTION() void HandleBaseCameraTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	UFUNCTION() void HandleCameraSourceEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	UFUNCTION() void HandleCinematicFinished();
	UFUNCTION() void HandleCinematicStopped();
	UFUNCTION() void HandleCinematicActorDestroyed(AActor* DestroyedActor);
	void FinishCinematicHandoff(bool bCameraReady);
	void CleanupRetiringFocusCamera();
	void HandleLookAction(const FInputActionValue& Value);
	void HandleLookInput(FVector2D Axis);
	void HandleZoomAction(const FInputActionValue& Value);
	void HandleCinematicSkipAction(const FInputActionValue& Value);
};
