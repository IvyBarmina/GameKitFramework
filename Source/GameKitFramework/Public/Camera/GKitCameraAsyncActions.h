#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraAsyncActions.generated.h"

class APlayerController;
class AGKitCameraDirector;
class UGKitInputRouterComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCameraAsyncHandleEvent, FGuid, Handle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitCameraAsyncFailed);

/** Latent-style Blueprint proxy for one Camera Shot request. */
UCLASS(BlueprintType, meta=(ExposedAsyncProxy="AsyncAction"))
class GAMEKITFRAMEWORK_API UGKitPlayCameraShotAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once when this Shot is the visible top request and its entry transition has completed."))
	FGKitCameraAsyncHandleEvent Activated;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once after visible Hold Duration elapses. The timer pauses while another request owns the view."))
	FGKitCameraAsyncHandleEvent Completed;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once after this Shot is explicitly stopped."))
	FGKitCameraAsyncHandleEvent Stopped;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="Broadcast once when the source or Director becomes invalid before normal completion."))
	FGKitCameraAsyncHandleEvent Interrupted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot", meta=(ToolTip="The request could not be started; no Activated or other terminal output will follow."))
	FGKitCameraAsyncFailed Failed;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject", AutoCreateRefTerm="Options", AdvancedDisplay="bBlockCameraInput,bBlockGameplayInput,bBlockInteractionInput,PlayerController", DisplayName="Play Camera Shot (Async)", ToolTip="Submit one Shot request to the local GKit Camera Director. The node exposes Activated, Completed, Stopped, Interrupted and Failed; it has no separate Started output. Submission is not activation: Activated fires after entry transition and visible ViewTarget ownership. Hold Duration counts only while this Shot owns the visible view; terminal events follow request release and its Exit Transition. Optional input blocks are owned here and released on every terminal path."))
	static UGKitPlayCameraShotAsyncAction* PlayCameraShotAsync(UObject* WorldContextObject,
		const FGKitCameraShotOptions& Options,
		bool bBlockCameraInput = false, bool bBlockGameplayInput = false, bool bBlockInteractionInput = false,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(ToolTip="Return this async request's GUID for handle-based Camera Director functions."))
	FGuid GetHandle() const { return RequestHandle; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(ToolTip="Stop this Shot using its own request handle."))
	bool Stop();

	virtual void Activate() override;

private:
	struct FQueuedShotEvent
	{
		FGuid Handle;
		bool bActivated = false;
		EGKitCameraShotEndReason EndReason = EGKitCameraShotEndReason::Completed;
	};

	UPROPERTY()
	FGKitCameraShotOptions ShotOptions;

	TWeakObjectPtr<UObject> WorldContext;
	TWeakObjectPtr<AActor> ContextActor;
	TWeakObjectPtr<APlayerController> RequestedController;
	TWeakObjectPtr<APlayerController> ActiveController;
	TWeakObjectPtr<AGKitCameraDirector> Director;
	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TArray<FQueuedShotEvent> PendingEvents;
	FGuid RequestHandle;
	FGuid InputPolicyOwner;
	bool bBlockCameraInput = false;
	bool bBlockGameplayInput = false;
	bool bBlockInteractionInput = false;
	bool bCallingPlay = false;
	bool bProcessingEvents = false;
	bool bTerminal = false;
	bool bActivationSent = false;
	bool bContextActorRequired = false;
	bool bOwnerEndedDuringPlay = false;

	UFUNCTION() void HandleShotActivated(FGuid Handle);
	UFUNCTION() void HandleShotEnded(FGuid Handle, EGKitCameraShotEndReason Reason);
	UFUNCTION() void HandleOwningActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void QueueEvent(const FQueuedShotEvent& Event);
	void ProcessPendingEvents();
	void ProcessQueuedEvent(const FQueuedShotEvent& Event);
	void Fail();
	void Finish();
};

/** Latent-style Blueprint proxy for one Director Level Sequence session. */
UCLASS(BlueprintType, meta=(ExposedAsyncProxy="AsyncAction"))
class GAMEKITFRAMEWORK_API UGKitPlayCinematicAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Broadcast once after SequencePlayer.Play returns while this exact session is still active."))
	FGKitCameraAsyncHandleEvent Started;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Explicit gameplay commit before terminal output, only when enabled and the session Finished or was Skipped. Skip may not execute intermediate Timeline events."))
	FGKitCameraAsyncHandleEvent CommitGameplayOutcome;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="The Sequence reached its natural end; follows commit when enabled."))
	FGKitCameraAsyncHandleEvent Finished;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Skip applied the visual end state; intermediate gameplay Timeline events are not guaranteed."))
	FGKitCameraAsyncHandleEvent Skipped;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Stop cancelled the Sequence at its current playhead. No gameplay commit is broadcast."))
	FGKitCameraAsyncHandleEvent Cancelled;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="The Director or Sequence source became invalid before a normal finish."))
	FGKitCameraAsyncHandleEvent Interrupted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="The session could not be prepared; no Started or other terminal output will follow."))
	FGKitCameraAsyncFailed Failed;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject", AutoCreateRefTerm="Options", AdvancedDisplay="bBlockCameraInput,bBlockGameplayInput,bBlockInteractionInput,PlayerController", DisplayName="Play Cinematic", ToolTip="Submit one Level Sequence session through the Director. Camera Cuts own ViewTarget and Exit Transition returns to the underlying request. Allow Skip in Cinematic Options permits programmatic Skip; Optional Enable Cinematic Skip Input additionally routes the existing InputProfile Skip Action to this session. When automatic routing is off, Skip can still be called by Blueprint. No camera-specific Input Action or Mapping Context is created."))
	static UGKitPlayCinematicAsyncAction* PlayCinematicAsync(UObject* WorldContextObject,
		const FGKitCinematicOptions& Options,
		bool bBlockCameraInput = false, bool bBlockGameplayInput = false, bool bBlockInteractionInput = false,
		UPARAM(DisplayName="Enable Cinematic Skip Input") bool bEnableCinematicSkipInput = false,
		UPARAM(DisplayName="Player Controller") APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Return this async session's GUID for handle-based Director functions."))
	FGuid GetSessionHandle() const { return SessionHandle; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Stop this Sequence at its current playhead. The session ends Cancelled without a gameplay commit."))
	bool Stop();

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Skip only when allowed. Applies the visual end state and may emit the one explicit commit."))
	bool Skip();

	virtual void Activate() override;

private:
	enum class EQueuedCinematicEvent : uint8 { Started, Commit, Ended };
	struct FQueuedCinematicEvent
	{
		FGuid Handle;
		EQueuedCinematicEvent Type = EQueuedCinematicEvent::Started;
		EGKitCinematicEndReason EndReason = EGKitCinematicEndReason::Finished;
	};

	UPROPERTY()
	FGKitCinematicOptions CinematicOptions;

	TWeakObjectPtr<UObject> WorldContext;
	TWeakObjectPtr<AActor> ContextActor;
	TWeakObjectPtr<APlayerController> RequestedController;
	TWeakObjectPtr<APlayerController> ActiveController;
	TWeakObjectPtr<AGKitCameraDirector> Director;
	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TArray<FQueuedCinematicEvent> PendingEvents;
	FGuid SessionHandle;
	FGuid InputPolicyOwner;
	bool bBlockCameraInput = false;
	bool bBlockGameplayInput = false;
	bool bBlockInteractionInput = false;
	bool bEnableCinematicSkipInput = false;
	bool bCallingPlay = false;
	bool bProcessingEvents = false;
	bool bTerminal = false;
	bool bStartedSent = false;
	bool bContextActorRequired = false;
	bool bOwnerEndedDuringPlay = false;

	UFUNCTION() void HandleCinematicStarted(FGuid Handle);
	UFUNCTION() void HandleCinematicCommit(FGuid Handle, EGKitCinematicEndReason Reason);
	UFUNCTION() void HandleCinematicEnded(FGuid Handle, EGKitCinematicEndReason Reason);
	UFUNCTION() void HandleCinematicSkipInputRequested();
	UFUNCTION() void HandleOwningActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void QueueEvent(const FQueuedCinematicEvent& Event);
	void ProcessPendingEvents();
	void ProcessQueuedEvent(const FQueuedCinematicEvent& Event);
	void Fail();
	void Finish();
};
