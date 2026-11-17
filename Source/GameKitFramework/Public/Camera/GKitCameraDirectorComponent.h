#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraDirectorComponent.generated.h"

class ALevelSequenceActor;
class UCameraComponent;
class UEnhancedInputComponent;
class UInputAction;
class UInputComponent;
class UGKitInputRouterComponent;
class UGKitApplicationSubsystem;
class AGKitTargetCameraActor;
class AGKitPlayerCameraManager;
class UMovieSceneSequencePlayer;
class UGKitUIFlowSubsystem;
class UGKitPawnCameraSourceComponent;
struct FInputActionValue;

/** Owns one local controller's camera requests; it does not own application phase or input mappings. */
UCLASS(BlueprintType, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitCameraDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraDirectorComponent();

	bool SetSceneCamera(UCameraComponent* Camera);

	bool SetSceneCameraWithTransition(UCameraComponent* Camera, const FViewTargetTransitionParams& Transition);

	bool FollowActor(AActor* TargetActor, const FViewTargetTransitionParams& Transition);

	bool SetOrbitCamera(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera = nullptr);

	bool SetOrbitCameraWithTransition(AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera,
		const FViewTargetTransitionParams& Transition);

	/** Allows an external system to request a native ViewTarget while retaining normal revision/readiness tracking. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests")
	bool RequestCameraActor(AActor* CameraActor, const FViewTargetTransitionParams& Transition);

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	EGKitCameraMode GetCurrentCameraMode() const { return CameraViewMode; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	AActor* GetCurrentCameraTarget() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	AActor* GetActiveCameraSource() const;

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

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Rig used for the automatic possessed-Pawn camera and ordinary FollowActor requests. */
	UPROPERTY(EditDefaultsOnly, Category="GKit|Camera|Startup")
	TSubclassOf<AGKitTargetCameraActor> DefaultStartupRigClass;

	UPROPERTY(EditDefaultsOnly, Category="GKit|Camera|Rigs")
	TSubclassOf<AGKitTargetCameraActor> OrbitCameraClass;

	UPROPERTY(EditDefaultsOnly, Category="GKit|Camera|Startup")
	bool bAutoSelectCameraOnPossess = true;

	/** Gameplay worlds can opt into camera readiness gating; Frontend and Loading roles are never blocked by this setting. */
	UPROPERTY(EditDefaultsOnly, Category="GKit|Camera|Readiness")
	bool bRequireCameraForGameplayReadiness = true;

	TWeakObjectPtr<AGKitPlayerCameraManager> CameraManager;
	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TWeakObjectPtr<UGKitApplicationSubsystem> ApplicationSubsystem;
	TWeakObjectPtr<UGKitUIFlowSubsystem> UIFlow;
	TWeakObjectPtr<APawn> FollowPawn;
	TWeakObjectPtr<AActor> CameraViewTarget;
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
	bool bCameraReadinessRequested = false;
	bool bOwnsHiddenGameplayHUD = false;
	TWeakObjectPtr<UWorld> CameraReadinessWorld;

	class APlayerController* GetOwningLocalController() const;
	AGKitPlayerCameraManager* ResolveCameraManager() const;
	bool ApplyCameraViewRequest(const FViewTargetTransitionParams* TransitionOverride = nullptr);
	bool EnsureFollowCamera(AActor* TargetActor);
	AGKitTargetCameraActor* GetActiveTargetCamera() const;
	bool CreateTemporaryCameraView(AActor* TargetActor, const FVector* WorldLocation, float ZoomDistance,
		const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid);
	void ReleaseTemporaryCameraTarget(bool bHoldPolicyUntilHandoff);
	void ApplyPresentationPolicy(const FGuid& Owner, bool bBlockGameplayInput, bool bBlockUIInput, bool bHideHUD);
	void ClearPresentationPolicy(const FGuid& Owner, bool bHideHUD);
	void SyncEnhancedInputBindings();
	void RemoveEnhancedInputBindings();
	void SelectStartupCamera(APawn* Pawn);
	UFUNCTION() void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION() void HandleWorldReadinessRequested(UWorld* World);
	UFUNCTION() void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	UFUNCTION() void HandleCinematicFinished();
	UFUNCTION() void HandleCinematicStopped();
	UFUNCTION() void HandleCinematicActorDestroyed(AActor* DestroyedActor);
	void FinishCinematicHandoff(bool bCameraReady);
	void CleanupRetiringFocusCamera();
	void HandleLookAction(const FInputActionValue& Value);
	void HandleZoomAction(const FInputActionValue& Value);
	void HandleCinematicSkipAction(const FInputActionValue& Value);
};
