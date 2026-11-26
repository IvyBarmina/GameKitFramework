#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCinematicCueComponent.generated.h"

class ALevelSequenceActor;
class APlayerController;
class AGKitCameraDirector;
class ULevelSequence;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCinematicCueStarted, FGuid, SessionHandle);

/** Optional, single-session authoring component for a short Level Sequence or its placed actor. */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent, DisplayName="GKit Cinematic Cue"))
class GAMEKITFRAMEWORK_API UGKitCinematicCueComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Source", meta=(ToolTip="Level Sequence asset to instantiate for this cue. Use either Sequence Asset or Existing Sequence Actor, not both. Camera Cuts own ViewTarget; entry uses a Cut because UE 5.8 does not prove a reliable Entry Blend."))
	TObjectPtr<ULevelSequence> SequenceAsset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Source", meta=(ToolTip="Optional placed LevelSequenceActor to play. Assign either this Actor or Sequence Asset, not both. Runtime binding overrides are isolated and restored when the cue ends if no external owner replaced them."))
	TObjectPtr<ALevelSequenceActor> ExistingSequenceActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Playback", meta=(ToolTip="Start the Sequence at its first frame each time this cue plays. When disabled, playback resumes from the actor's current cursor."))
	bool bStartFromBeginning = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Playback", meta=(ToolTip="Allow Skip to call GoToEndAndStop and apply the visual end state. Skip is not guaranteed to execute every gameplay event along the Timeline; Stop cancels at the current position and never commits."))
	bool bAllowSkip = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Return", meta=(ToolTip="Resume restores the previous rig's logical view state while tracking current target positions. Reinitialize calculates fresh transient state from the current Pawn, Controller and targets; it does not restore a stale Pawn world position."))
	EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Return", meta=(ToolTip="Transition back to the Director's underlying request after Finished, Skipped, Cancelled Stop, or interruption. Sequence entry remains a Camera Cut because UE 5.8 Camera Cuts can take over ViewTarget; Exit Transition controls the return. A negative duration uses the Director default; zero cuts."))
	FGKitCameraTransition ExitTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Bindings", meta=(ToolTip="Optional runtime role assignments. Every Binding Tag must be unique in this array and identify exactly one named Sequencer Object Binding; duplicate or ambiguous tags reject playback."))
	TArray<FGKitCinematicBinding> RuntimeBindings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Cinematic|Gameplay", meta=(ToolTip="Broadcast On Commit Gameplay Outcome once before OnEnded, only for Finished or Skipped. This is the explicit gameplay commit; it is independent of internal Timeline gameplay events and is not called for Stop or interruption."))
	bool bCommitGameplayOutcomeOnFinishedOrSkipped = false;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(AdvancedDisplay="PlayerController", ToolTip="Start this cue as the Director's one active cinematic session. OnStarted fires only after SequencePlayer.Play and while the same session remains active. Returns its Session Handle or invalid if preparation is rejected."))
	FGuid Play(APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Cancel this cue at its current playhead. Stop ends with Cancelled, restores this session's owned state, and never applies the gameplay commit."))
	bool Stop();

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Skip only when Allow Skip is enabled. Calls GoToEndAndStop, ends with Skipped and may emit the explicit gameplay commit once; it does not replay all intermediate gameplay Timeline events."))
	bool Skip();

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Cinematic")
	bool IsPlaying() const { return ActiveSessionHandle.IsValid(); }

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Cinematic")
	FGuid GetSessionHandle() const { return ActiveSessionHandle; }

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Broadcast after SequencePlayer.Play returns, only if this exact session is still active. The event can immediately call Stop or Skip."))
	FGKitCinematicCueStarted OnStarted;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Broadcast after old session state and tokens are cleaned. Finished and Skipped commits run first; callbacks may start the next Cue."))
	FGKitCinematicSessionEnded OnEnded;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Cinematic", meta=(ToolTip="Explicit gameplay commit broadcast exactly once before OnEnded for Finished or Skipped only. It does not depend on all Timeline gameplay events having executed."))
	FGKitCinematicSessionEnded OnCommitGameplayOutcome;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class AGKitCameraDirector;

	void HandleSessionPrepared(AGKitCameraDirector* Director, FGuid SessionHandle);
	void HandleSessionCleared(FGuid SessionHandle);
	void HandleSessionStarted(AGKitCameraDirector* Director, FGuid SessionHandle);
	void HandleSessionCommit(FGuid SessionHandle, EGKitCinematicEndReason Reason);
	void HandleSessionEnded(FGuid SessionHandle, EGKitCinematicEndReason Reason);

	TWeakObjectPtr<AGKitCameraDirector> ActiveDirector;
	FGuid ActiveSessionHandle;
};
