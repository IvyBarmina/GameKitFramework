#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Containers/Ticker.h"
#include "TimerManager.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraDirector.generated.h"

class ALevelSequenceActor;
class APawn;
class UCanvas;
class UCameraComponent;
class FDebugDisplayInfo;
class UGKitCameraOperatorComponent;
class UGKitCameraSyncComponent;
class UGKitCinematicCueComponent;
class UGKitMoveCameraAsyncAction;
class UMovieSceneBindingOverrides;
class UMovieSceneSequencePlayer;
class USceneComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitActiveCameraSourceChanged, AActor*, Source, UCameraComponent*, Camera);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGKitCameraViewEvent, FGuid, Handle, AActor*, Source, int64, Revision);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCameraViewInterrupted, FGuid, Handle, int64, Revision);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCameraShotActivated, FGuid, Handle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCameraShotEnded, FGuid, Handle, EGKitCameraShotEndReason, Reason);
DECLARE_MULTICAST_DELEGATE_OneParam(FGKitCameraPossessionResolved, APawn*);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCinematicSessionStarted, FGuid, SessionHandle);

/** One local player's camera source arbiter, request stack, and native ViewTarget transitions. Directors do not route Look/Zoom; Input Router resolves the Director's active Operator when explicitly assigned to Active GKit Rig. */
UCLASS(Blueprintable, meta=(DisplayName="GKit Camera Director", ToolTip="Selects camera sources and blends the single request stack into the actual ViewTarget. It does not route Look or Zoom input."))
class GAMEKITFRAMEWORK_API AGKitCameraDirector : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Fallback Gameplay Rig Class", ToolTip="Gameplay fallback only: spawned when the possessed Pawn has no usable camera source. The class must contain a Camera Operator and Camera Component. This is not the default for authored shots or temporary cinematic views."))
	TSubclassOf<AActor> DefaultRigClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Default Cinematic Rig Class", ToolTip="Prepared GKit rig spawned when a camera factory, Camera Shot, or implicit temporary view needs a new rig and no explicit Rig Class or Camera Source is supplied. Explicit values take precedence. A temporary-view request may reuse a compatible active Operator; factory and Shot defaults do not depend on the active camera's Anchor. Never replaces Fallback Gameplay Rig Class."))
	TSubclassOf<AActor> DefaultCinematicRigClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Default Blend Time", ClampMin="0.0", Units="s", ToolTip="ViewTarget blend duration used when a camera request does not specify its own transition. Zero cuts immediately. This affects Director transitions, not the rig's tracking damping."))
	float DefaultBlendTime = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Default Blend Function", ToolTip="ViewTarget easing used when a camera request does not specify its own transition function. It changes the blend curve, not camera evaluation."))
	TEnumAsByte<EViewTargetBlendFunction> DefaultBlendFunction = VTBlend_Cubic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Default Blend Exponent", ClampMin="0.0", ToolTip="ViewTarget blend exponent for compatible functions when a request does not specify one. It does not affect DampedTrack, Aim, or Composer response."))
	float DefaultBlendExponent = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Director", meta=(DisplayName="Lock Default Outgoing View", ToolTip="Copy and hold the outgoing POV when a request uses Director default transition settings. This does not freeze the camera rig or its target; it only fixes the blend's outgoing view."))
	bool bDefaultLockOutgoing = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit Camera|Debug", meta=(DisplayName="Draw Director", ToolTip="When ShowDebug Camera is active, draw Director source, actual ViewTarget, external takeover, stack, and transition state. This does not draw or alter camera behavior."))
	bool bDrawDirectorDebug = false;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Debug", meta=(DisplayName="Set Director Debug Enabled", ToolTip="Set the Director's existing Draw Director layer at runtime without editing Details or reconstructing components. The layer is visible only while ShowDebug Camera is active and does not change camera requests."))
	void SetDirectorDebugEnabled(bool bEnabled) { bDrawDirectorDebug = bEnabled; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Activation,Transition", DisplayName="Use Camera (Add View Request)", ToolTip="Required existing Camera Source Actor and owned Camera Component. Adds a view request to the Director stack and may change the actual ViewTarget using Transition; it does not spawn an Actor. Optional Activation keeps the source's current Anchor/Aim targets by default. Release the returned handle to restore the underlying request; the request is also removed when its source ends play."))
	FGuid UseCamera(AActor* Source, UCameraComponent* Camera, const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Activation,Transition", DisplayName="Create & Activate Camera Rig", ToolTip="Spawn the selected Rig Class (or Default Cinematic Rig Class when omitted) at the possessed Pawn's world location, or world origin without a Pawn, using identity world rotation. If neither class is configured, this returns an invalid handle. Initialize the Operator from the current Pawn/Controller and the rig's authored Anchor and Initial Camera Orientation, apply Activation, and submit an active Director request. The Anchor and continuous Camera Orientation Source may subsequently move or rotate the camera. Transition may change ViewTarget; this does not use Fallback Gameplay Rig Class."))
	FGuid CreateCamera(TSubclassOf<AActor> RigClass, const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(DisplayName="Spawn Simple Camera (Inactive)", ToolTip="Spawn a Simple CameraActor at this absolute world camera transform. Returns an inactive Camera Handle and does not change ViewTarget; call Blend To Camera to activate it."))
	FGuid CreateCameraAtTransform(FTransform WorldCameraTransform);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(DisplayName="Spawn Camera Rig (Inactive)", ToolTip="Spawn the explicit Rig Class, or Default Cinematic Rig Class when omitted, at Initial Transform. If neither class is configured, this returns an invalid handle. A successful call returns an inactive Camera Handle and does not change ViewTarget; call Blend To Camera to activate it. Never uses Fallback Gameplay Rig Class."))
	FGuid CreateCameraFromRig(TSubclassOf<AActor> RigClass, FTransform InitialTransform);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(DisplayName="Spawn Default Cinematic Rig (Inactive)", ToolTip="Spawn the configured Default Cinematic Rig Class at Initial Transform. If no class is configured, this returns an invalid handle. A successful call returns an inactive Camera Handle and does not change ViewTarget; call Blend To Camera to activate it."))
	FGuid CreateDefaultCinematicCamera(FTransform InitialTransform);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(AutoCreateRefTerm="Transition", DisplayName="Blend To Camera", ToolTip="Activate or re-activate a previously spawned inactive Camera Handle on the existing request stack, using this ViewTarget transition. Does not spawn a camera."))
	bool BlendToCamera(FGuid CameraHandle, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(AutoCreateRefTerm="Target", ToolTip="Set or clear the Anchor on the specific created rig represented by Camera Handle. A simple CameraActor has no Anchor."))
	bool SetCameraAnchor(FGuid CameraHandle, const FGKitCameraTarget& Target, bool bSnap = false);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(AutoCreateRefTerm="Target", ToolTip="Set the Aim Target on the specific created rig. For a simple CameraActor, this directly points at the target's current world position; call again to update it."))
	bool SetCameraAimTarget(FGuid CameraHandle, const FGKitCameraTarget& Target, bool bSnap = false);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(ToolTip="Set screen-space composition for the specific created rig. A simple CameraActor has no Composer."))
	bool SetCameraScreenPosition(FGuid CameraHandle, FVector2D NormalizedUV);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Create")
	AActor* GetCreatedCameraSource(FGuid CameraHandle) const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Create")
	UCameraComponent* GetCreatedCameraComponent(FGuid CameraHandle) const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Create")
	UGKitCameraOperatorComponent* GetCreatedCameraOperator(FGuid CameraHandle) const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(ToolTip="Set an absolute world transform on a created Simple Camera. Use Move Rig Anchor To Transform for an authored GKit rig."))
	bool SetSimpleCameraWorldTransform(FGuid CameraHandle, FTransform WorldTransform);

	/** A null Pawn resolves to the currently possessed Pawn and follows future possession changes. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Activation,Transition", ToolTip="Optional Pawn defaults to the currently possessed Pawn and follows subsequent possession changes; pass a Pawn to request it explicitly. Optional Activation keeps its current Anchor/Aim targets when left unchanged. Transition controls the ViewTarget blend; releasing this request returns to the underlying view."))
	FGuid RequestPawnView(APawn* Pawn, const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Transition", ToolTip="Required Actor or Scene Component target. Reuses the active GKit rig when it has an Anchor, otherwise asks the Director to spawn Default Cinematic Rig Class; if no class is configured, the request fails. Transition controls the ViewTarget change; release the returned request handle to restore the underlying view."))
	FGuid RequestTemporaryViewToTarget(UObject* Target, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Transition", ToolTip="Required world transform used as an Anchor target, not an absolute camera transform. Reuses the active GKit rig when it has an Anchor, otherwise asks the Director to spawn Default Cinematic Rig Class; if no class is configured, the request fails. Transition controls the ViewTarget change; release the returned request handle to restore the underlying view."))
	FGuid RequestTemporaryViewToTransform(FTransform WorldTransform, const FGKitCameraTransition& Transition);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(AutoCreateRefTerm="Transition", ToolTip="Required handle returned by a camera request, Shot, or created camera. Removes only that request and applies Transition/Return Mode to reveal the underlying request. A created temporary Actor is destroyed after it is no longer in use."))
	bool ReleaseCamera(FGuid Handle, const FGKitCameraTransition& Transition, EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume);

	/** Bind an existing request to an Actor's lifetime. Used by compound Blueprint operations that also own an input route. */
	bool SetCameraRequestOwner(FGuid Handle, AActor* LifecycleOwnerActor);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(AutoCreateRefTerm="Options", DisplayName="Add Shot To Stack", ToolTip="Submit one Shot request to the existing Director stack and return its handle. This synchronous call provides no completion delegates; use Play Camera Shot (Async) for lifecycle outputs. Entry Transition runs after submission. Activated is reached after entry blend and top request visibility. Hold Duration counts only while the shot owns the visible ViewTarget. Completion or Stop releases this request and uses its Exit Transition."))
	FGuid PlayCameraShot(const FGKitCameraShotOptions& Options);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(ToolTip="Required Shot request handle. Stops only this Shot and runs its configured Exit Transition/Return Mode. Use the async node for lifecycle output delegates."))
	bool StopCameraShot(FGuid Handle);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Request", meta=(ToolTip="Check whether this exact Director request handle is still registered. This does not indicate that the request currently owns the visible ViewTarget."))
	bool IsCameraRequestRegistered(FGuid Handle) const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Request", meta=(ToolTip="Check whether the Director transition associated with this handle has completed. It does not prove that a hidden request is currently visible."))
	bool IsCameraTransitionComplete(FGuid Handle) const;

	void RegisterCameraMove(FGuid CameraHandle, UGKitMoveCameraAsyncAction* MoveAction);
	void UnregisterCameraMove(FGuid CameraHandle, UGKitMoveCameraAsyncAction* MoveAction);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(ToolTip="Return the Operator for the Director's logical active GKit camera. None is returned for a Simple Camera or external ViewTarget takeover."))
	UGKitCameraOperatorComponent* GetActiveOperator() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(ToolTip="Return the Director's logical active camera source. This can differ from the actual ViewTarget during external takeover or transition."))
	AActor* GetActiveCameraSource() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(ToolTip="Return the Camera Component belonging to the Director's logical active source, or None for external/unsupported sources."))
	UCameraComponent* GetActiveCameraComponent() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(ToolTip="Return the final PlayerCameraManager viewpoint after the current blend or Sequencer Camera Cut. This is the rendered POV, not the rig's logical rotation."))
	bool GetFinalPlayerViewpoint(FVector& Location, FRotator& Rotation) const;

	/** Logical orientation of the current GKit rig, separate from ControlRotation and rendered/blended POV. */
	bool GetCameraLookRotation(FRotator& OutRotation) const;
	/** Final rendered rotation from PlayerCameraManager's cache, including blends and Sequencer cuts. */
	FRotator GetCameraViewRotation() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	bool IsCameraReady() const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Target", meta=(DisplayName="Set Active Anchor Target", ToolTip="Change the active rig's follow/position target without replacing its camera request."))
	bool SetActiveCameraAnchor(const FGKitCameraTarget& Target, bool bSnap = false);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Target", meta=(DisplayName="Set Active Aim Target", ToolTip="Change the separate point the active rig looks toward or frames on screen. This does not move the rig anchor."))
	bool SetActiveCameraAimTarget(const FGKitCameraTarget& Target, bool bSnap = false);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Composition", meta=(ToolTip="Set the normalized viewport position that the active Constraints Composer should keep its Aim Target near."))
	bool SetActiveScreenPosition(FVector2D NormalizedUV);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Source", meta=(ToolTip="Register an existing Actor and its owned Camera Component as a resolvable source. This does not create a camera or activate a request."))
	bool RegisterCameraSource(AActor* Source, UCameraComponent* Camera = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Source", meta=(ToolTip="Remove an existing source registration. Requests referencing the Actor remain subject to their normal source lifetime and resolution rules."))
	bool UnregisterCameraSource(AActor* Source);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Source", meta=(ToolTip="Check whether this Actor currently has an explicit Director source registration."))
	bool IsCameraSourceRegistered(AActor* Source) const;

	/** External owners may nest takeovers. End must use the token returned by Begin. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|External", meta=(ToolTip="Begin a nested external camera takeover and return its unique token. This does not change Look/Zoom routing; the external owner must set the ViewTarget and later end this exact token."))
	int64 BeginExternalCameraControl();

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|External", meta=(ToolTip="End only the matching external takeover token. Optional Return Mode selects Resume or Reinitialize when the Director regains control."))
	bool EndExternalCameraControl(int64 Token, EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|External", meta=(ToolTip="Return whether at least one external owner currently holds camera control."))
	bool IsExternalCameraControlActive() const { return ExternalTokens.Num() > 0; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Required existing Cinematic Cue component. Starts it as the Director's single cinematic session; this does not create a second stack or manager."))
	FGuid PlayCinematicCue(UGKitCinematicCueComponent* Cue);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(AutoCreateRefTerm="Options", ToolTip="Start a Level Sequence using the Director's single cinematic session. Camera Cuts own ViewTarget; entry is a Cut, and Exit Transition returns to the underlying GKit request."))
	FGuid PlayCinematic(const FGKitCinematicOptions& Options);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Stop this session at its current Sequence playhead. Stop does not apply the visual end state or commit gameplay outcome."))
	bool StopCinematic(FGuid SessionHandle);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Skip this session only when its options allow Skip. The Sequence applies its visual end state; intermediate gameplay events are not guaranteed."))
	bool SkipCinematic(FGuid SessionHandle);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Alignment")
	AController* GetOwningController() const;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitActiveCameraSourceChanged OnActiveCameraSourceChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitCameraViewEvent OnTransitionStarted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitCameraViewEvent OnTransitionCompleted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera")
	FGKitCameraViewInterrupted OnTransitionInterrupted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Broadcast after SequencePlayer.Play returns, only while the same session remains active."))
	FGKitCinematicSessionStarted OnCinematicStarted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Direct PlayCinematic commit event. Cue sessions report their single commit through CinematicCueComponent::OnCommitGameplayOutcome."))
	FGKitCinematicSessionEnded OnCinematicCommitGameplayOutcome;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Broadcast after the old Sequence state, binding overrides, input policy and camera token are cleaned."))
	FGKitCinematicSessionEnded OnCinematicEnded;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once after this shot becomes the top GKit request, its entry transition is complete, and it is the active ViewTarget."))
	FGKitCameraShotActivated OnCameraShotActivated;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once after this shot's request and its owned input policy have been cleaned up. Completed means visible HoldDuration elapsed; Stopped is explicit; Interrupted means a required source became invalid."))
	FGKitCameraShotEnded OnCameraShotEnded;

	FGKitCameraPossessionResolved OnCameraPossessionResolved;

protected:
	virtual void InitializeFor(APlayerController* PC) override;
	virtual void BeginPlay() override;
	virtual void DoUpdateCamera(float DeltaTime) override;
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FRuntimeTarget
	{
		bool bSet = false;
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<USceneComponent> Component;
		FName Socket = NAME_None;
		bool bWorld = false;
		FTransform WorldTransform = FTransform::Identity;
	};

	struct FRuntimeCameraState
	{
		FRuntimeTarget Anchor;
		FRuntimeTarget Focus;
	};

	struct FRuntimeActivation
	{
		EGKitCameraTargetAction AnchorAction = EGKitCameraTargetAction::Keep;
		FRuntimeTarget Anchor;
		EGKitCameraTargetAction FocusAction = EGKitCameraTargetAction::Keep;
		FRuntimeTarget Focus;
	};

	struct FCameraRequest
	{
		FGuid Handle;
		TWeakObjectPtr<AActor> Source;
		TWeakObjectPtr<AActor> LifecycleOwner;
		TWeakObjectPtr<UCameraComponent> Camera;
		TWeakObjectPtr<APawn> ExplicitPawn;
		FRuntimeActivation Activation;
		FRuntimeCameraState EffectiveState;
		FGKitCameraOperatorRuntimeState OperatorState;
		FViewTargetTransitionParams Transition;
		bool bCurrentPawn = false;
		bool bUseOperator = true;
		bool bUseCalcCamera = false;
	};

	struct FCameraShotState
	{
		FGuid Handle;
		FGKitCameraTransition ExitTransition;
		EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume;
		double RemainingHoldSeconds = 0.0;
		bool bHoldUntilReleased = false;
		bool bActivated = false;
	};

	struct FCreatedCameraResource
	{
		TWeakObjectPtr<AActor> Source;
		TWeakObjectPtr<UCameraComponent> Camera;
		TWeakObjectPtr<UGKitCameraOperatorComponent> Operator;
		FGuid RequestHandle;
		bool bReleaseRequested = false;
	};

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> OwnedRigs;
	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> OwnedSequenceActor = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMovieSceneBindingOverrides> SavedSequenceBindingOverrides = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMovieSceneBindingOverrides> TemporarySequenceBindingOverrides = nullptr;

	TMap<FGuid, FCameraRequest> Requests;
	TMap<FGuid, FCreatedCameraResource> CreatedCameraResources;
	TMap<FGuid, TWeakObjectPtr<UGKitMoveCameraAsyncAction>> ActiveCameraMoves;
	TMap<FGuid, FCameraShotState> CameraShots;
	TArray<FGuid> RequestOrder;
	TArray<TPair<FGuid, EGKitCameraShotEndReason>> PendingCameraShotEndEvents;
	TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UCameraComponent>> RegisteredSources;
	mutable TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UGKitCameraOperatorComponent>> Operators;
	mutable TMap<TWeakObjectPtr<AActor>, uint64> OperatorReconstructionGraceFrames;
	TSet<TWeakObjectPtr<UGKitCameraOperatorComponent>> DirectorEvaluatedOperators;
	TWeakObjectPtr<AActor> ActiveSource;
	TWeakObjectPtr<UCameraComponent> ActiveCamera;
	TWeakObjectPtr<AActor> LockedOutgoingSource;
	FMinimalViewInfo LockedOutgoingPOV;
	FCameraRequest BaseCamera;
	TWeakObjectPtr<APawn> BasePawn;
	TWeakObjectPtr<APawn> PossessedPawn;
	TWeakObjectPtr<UGKitCameraSyncComponent> PossessedSync;
	TWeakObjectPtr<ALevelSequenceActor> SequenceActor;
	TWeakObjectPtr<UMovieSceneSequencePlayer> SequencePlayer;
	TWeakObjectPtr<UGKitCinematicCueComponent> ActiveCinematicCue;
	TSet<int64> ExternalTokens;
	TSet<TWeakObjectPtr<AActor>> ObservedActors;
	FTSTicker::FDelegateHandle PossessionTicker;
	FTimerHandle SequenceStopFallbackTimer;
	FGuid ActiveHandle;
	FGuid ActiveCinematicSessionHandle;
	FGuid TransitionHandle;
	int64 NextExternalToken = 0;
	int64 SequenceExternalToken = 0;
	int64 TransitionRevision = 0;
	EGKitCinematicEndReason SequenceEndReason = EGKitCinematicEndReason::Finished;
	EGKitCameraReturnMode SequenceReturnMode = EGKitCameraReturnMode::Resume;
	FGKitCameraTransition SequenceExitTransition;
	bool bOwnsSequenceActor = false;
	bool bHasSavedSequenceBindingOverrides = false;
	bool bCinematicAllowSkip = false;
	bool bCinematicCommitGameplayOutcome = false;
	bool bCinematicStopRequested = false;
	bool bCinematicPlayCallInProgress = false;
	bool bCinematicStoppedDuringPlayCall = false;
	bool bPendingPossession = false;
	bool bTransitionPending = false;
	bool bHasPOV = false;
	bool bHasLockedOutgoingPOV = false;
	bool bEnding = false;
	bool bCinematicEnding = false;
	bool bResolvingView = false;
	bool bResolveViewAgain = false;
	bool bHasDeferredViewTransition = false;
	FViewTargetTransitionParams DeferredViewTransition;
	bool bBroadcastingShotEndEvents = false;
	bool bDeferringShotEndEvents = false;
	EGKitCameraReturnMode PendingReturnMode = EGKitCameraReturnMode::Resume;
	bool bReturningToPreviousRequest = false;

	APlayerController* LocalController() const;
	UGKitCameraOperatorComponent* FindOperator(AActor* Source) const;
	bool IsOperatorReconstructionPending(AActor* Source) const;
	bool TryRestoreBaseCameraFromGameplayFallback();
	UGKitCameraSyncComponent* FindSync(APawn* Pawn) const;
	bool ResolveCamera(AActor* Source, UCameraComponent* ExplicitCamera, UCameraComponent*& OutCamera);
	FGuid SubmitRequest(FCameraRequest Request);
	bool ResolveBaseCamera(FCameraRequest& OutBase);
	bool ResolveTopCamera(FCameraRequest& OutRequest);
	bool ApplyRequest(const FCameraRequest& Request);
	bool PrepareRuntimeState(UGKitCameraOperatorComponent* Operator, const FRuntimeCameraState& Base,
		const FRuntimeActivation& Activation, FRuntimeCameraState& OutState) const;
	FRuntimeCameraState CaptureRuntimeState(const UGKitCameraOperatorComponent* Operator) const;
	static FRuntimeActivation ToRuntimeActivation(const FGKitCameraActivation& Activation);
	bool ApplyRuntimeState(UGKitCameraOperatorComponent* Operator, const FRuntimeCameraState& State, bool bSnap);
	static FRuntimeTarget ToRuntimeTarget(const FGKitCameraTarget& Target);
	static FGKitCameraTarget ToBlueprintTarget(const FRuntimeTarget& Target);
	void ResolveView(const FViewTargetTransitionParams* TransitionOverride = nullptr);
	bool FinalizeCameraRequest(FGuid Handle, EGKitCameraShotEndReason Reason,
		const FGKitCameraTransition* TransitionOverride, EGKitCameraReturnMode ReturnMode, bool bResolveViewAfter);
	void FlushCameraShotEndEvents();
	void UpdatePossession();
	void BindPawn(APawn* Pawn);
	void CancelPossessionCheck();
	bool CompletePendingPossession(float DeltaTime);
	void UpdateCameraSync();
	void RefreshOperatorEvaluationOwnership();
	void PruneOwnedRigs();
	void RefreshObservedActors();
	bool IsRigInUse(AActor* Actor) const;
	FViewTargetTransitionParams DefaultTransition() const;
	UFUNCTION() void HandlePossessionChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION() void HandleSourceEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	UFUNCTION() void HandleControllerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	UFUNCTION() void HandleSequenceFinished();
	UFUNCTION() void HandleSequenceStopped();
	UFUNCTION() void HandleSequenceDestroyed(AActor* Actor);
	void HandleSequenceStoppedDeferred(FGuid ExpectedSession, TWeakObjectPtr<UMovieSceneSequencePlayer> ExpectedPlayer);
	void ClearSequenceBindings();
	bool EndExternalCameraControlWithTransition(int64 Token, EGKitCameraReturnMode ReturnMode,
		const FGKitCameraTransition& Transition);
	void FinalizeCinematicSession(EGKitCinematicEndReason Reason);
	FGuid PlayCinematicInternal(const FGKitCinematicOptions& Options, UGKitCinematicCueComponent* Cue);
	void CleanupFailedCinematicPreparation(ALevelSequenceActor* Actor, bool bOwnedActor,
		UMovieSceneBindingOverrides* OriginalOverrides, UMovieSceneBindingOverrides* TemporaryOverrides);
};
