#include "Camera/GKitCameraDirector.h"

#include "Camera/GKitCinematicCueComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieSceneBindingOverrides.h"
#include "MovieSceneSequencePlayer.h"
#include "MovieSceneSequencePlaybackSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraDirectorCinematics, Log, All);

FGuid AGKitCameraDirector::PlayCinematicCue(UGKitCinematicCueComponent* Cue)
{
	if (!IsValid(Cue) || Cue->GetWorld() != GetWorld()) return FGuid();
	FGKitCinematicOptions Options;
	Options.SequenceAsset = Cue->SequenceAsset;
	Options.ExistingSequenceActor = Cue->ExistingSequenceActor;
	Options.bStartFromBeginning = Cue->bStartFromBeginning;
	Options.bAllowSkip = Cue->bAllowSkip;
	Options.ReturnMode = Cue->ReturnMode;
	Options.ExitTransition = Cue->ExitTransition;
	Options.RuntimeBindings = Cue->RuntimeBindings;
	Options.bCommitGameplayOutcomeOnFinishedOrSkipped = Cue->bCommitGameplayOutcomeOnFinishedOrSkipped;
	return PlayCinematicInternal(Options, Cue);
}

FGuid AGKitCameraDirector::PlayCinematic(const FGKitCinematicOptions& Options)
{
	return PlayCinematicInternal(Options, nullptr);
}

FGuid AGKitCameraDirector::PlayCinematicInternal(const FGKitCinematicOptions& Options, UGKitCinematicCueComponent* Cue)
{
	if ((Cue && (!IsValid(Cue) || Cue->GetWorld() != GetWorld()))
		|| ActiveCinematicSessionHandle.IsValid() || SequencePlayer.IsValid() || bCinematicEnding || bEnding) return FGuid();
	const AActor* RequestOwner = Cue ? Cue->GetOwner() : this;
	const bool bHasAsset = IsValid(Options.SequenceAsset);
	const bool bHasActor = IsValid(Options.ExistingSequenceActor);
	if (bHasAsset == bHasActor)
	{
		UE_LOG(LogGKitCameraDirectorCinematics, Warning,
			TEXT("Cinematic request from %s must select exactly one Sequence Asset or Existing Sequence Actor."), *GetNameSafe(RequestOwner));
		return FGuid();
	}

	ALevelSequenceActor* Actor = nullptr;
	ULevelSequencePlayer* Player = nullptr;
	bool bOwnsActor = false;
	UMovieSceneBindingOverrides* OriginalOverrides = nullptr;
	UMovieSceneBindingOverrides* TemporaryOverrides = nullptr;
	if (bHasActor)
	{
		Actor = Options.ExistingSequenceActor;
		if (Actor->GetWorld() != GetWorld() || !Actor->GetSequence() || !Actor->GetSequencePlayer())
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("Cinematic request from %s references an invalid or foreign LevelSequenceActor."), *GetNameSafe(RequestOwner));
			return FGuid();
		}
		Player = Actor->GetSequencePlayer();
		if (Player->IsPlaying())
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("Cinematic request from %s cannot take over a Sequence Actor that is already playing."), *GetNameSafe(RequestOwner));
			return FGuid();
		}
		OriginalOverrides = Actor->BindingOverrides;
		TemporaryOverrides = OriginalOverrides
			? DuplicateObject<UMovieSceneBindingOverrides>(OriginalOverrides, Actor)
			: NewObject<UMovieSceneBindingOverrides>(Actor);
		if (!TemporaryOverrides)
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("Cinematic request from %s could not isolate Sequence binding overrides."), *GetNameSafe(RequestOwner));
			return FGuid();
		}
		Actor->BindingOverrides = TemporaryOverrides;
	}
	else
	{
		FMovieSceneSequencePlaybackSettings Settings;
		Settings.bAutoPlay = false;
		Player = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), Options.SequenceAsset, Settings, Actor);
		bOwnsActor = IsValid(Actor);
		if (!IsValid(Player) || !IsValid(Actor))
		{
			CleanupFailedCinematicPreparation(Actor, bOwnsActor, nullptr, nullptr);
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("Cinematic request from %s could not create a runtime Sequence player."), *GetNameSafe(RequestOwner));
			return FGuid();
		}
	}

	const auto ResolveBindingActor = [this, Cue](const FGKitCinematicBinding& Binding) -> AActor*
	{
		AActor* Result = nullptr;
		switch (Binding.Role)
		{
		case EGKitCinematicBindingRole::CurrentPawn:
			Result = LocalController() ? LocalController()->GetPawn() : nullptr;
			break;
		case EGKitCinematicBindingRole::ExplicitActor:
			Result = Binding.ExplicitActor;
			break;
		case EGKitCinematicBindingRole::CueOwner:
			Result = IsValid(Cue) ? Cue->GetOwner() : nullptr;
			break;
		default:
			break;
		}
		return IsValid(Result) && Result->GetWorld() == GetWorld() ? Result : nullptr;
	};
	TSet<FName> RuntimeBindingTags;
	for (const FGKitCinematicBinding& Binding : Options.RuntimeBindings)
	{
		if (Binding.BindingTag.IsNone())
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("Cinematic request from %s contains a runtime binding row with no Sequencer Binding Tag."), *GetNameSafe(RequestOwner));
			CleanupFailedCinematicPreparation(Actor, bOwnsActor, OriginalOverrides, TemporaryOverrides);
			return FGuid();
		}
		if (RuntimeBindingTags.Contains(Binding.BindingTag))
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning,
				TEXT("Cinematic request from %s assigns Sequencer binding tag '%s' more than once."),
				*GetNameSafe(RequestOwner), *Binding.BindingTag.ToString());
			CleanupFailedCinematicPreparation(Actor, bOwnsActor, OriginalOverrides, TemporaryOverrides);
			return FGuid();
		}
		RuntimeBindingTags.Add(Binding.BindingTag);
		const TArray<FMovieSceneObjectBindingID>& Matches = Actor->FindNamedBindings(Binding.BindingTag);
		if (Matches.Num() != 1)
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning,
				TEXT("Cinematic request from %s expected exactly one Sequencer binding tagged '%s', found %d."),
				*GetNameSafe(RequestOwner), *Binding.BindingTag.ToString(), Matches.Num());
			CleanupFailedCinematicPreparation(Actor, bOwnsActor, OriginalOverrides, TemporaryOverrides);
			return FGuid();
		}
		AActor* BoundActor = ResolveBindingActor(Binding);
		if (!IsValid(BoundActor))
		{
			UE_LOG(LogGKitCameraDirectorCinematics, Warning,
				TEXT("Cinematic request from %s could not resolve Actor role for Sequencer binding '%s'."),
				*GetNameSafe(RequestOwner), *Binding.BindingTag.ToString());
			CleanupFailedCinematicPreparation(Actor, bOwnsActor, OriginalOverrides, TemporaryOverrides);
			return FGuid();
		}
		TArray<AActor*> BoundActors;
		BoundActors.Add(BoundActor);
		Actor->SetBinding(Matches[0], BoundActors, false);
	}

	const int64 ExternalToken = BeginExternalCameraControl();
	if (ExternalToken == 0)
	{
		CleanupFailedCinematicPreparation(Actor, bOwnsActor, OriginalOverrides, TemporaryOverrides);
		return FGuid();
	}
	const FGuid SessionHandle = FGuid::NewGuid();
	ActiveCinematicSessionHandle = SessionHandle;
	ActiveCinematicCue = Cue;
	SequenceActor = Actor;
	SequencePlayer = Player;
	OwnedSequenceActor = bOwnsActor ? Actor : nullptr;
	SavedSequenceBindingOverrides = bOwnsActor ? nullptr : OriginalOverrides;
	TemporarySequenceBindingOverrides = bOwnsActor ? nullptr : TemporaryOverrides;
	bOwnsSequenceActor = bOwnsActor;
	bHasSavedSequenceBindingOverrides = !bOwnsActor;
	SequenceExternalToken = ExternalToken;
	SequenceReturnMode = Options.ReturnMode;
	SequenceExitTransition = Options.ExitTransition;
	bCinematicAllowSkip = Options.bAllowSkip;
	bCinematicCommitGameplayOutcome = Options.bCommitGameplayOutcomeOnFinishedOrSkipped;
	bCinematicStopRequested = false;
	SequenceEndReason = EGKitCinematicEndReason::Cancelled;
	Player->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleSequenceFinished);
	Player->OnStop.AddUniqueDynamic(this, &ThisClass::HandleSequenceStopped);
	Actor->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleSequenceDestroyed);
	if (IsValid(Cue)) Cue->HandleSessionPrepared(this, SessionHandle);
	if (Options.bStartFromBeginning)
	{
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(0.0f, EUpdatePositionMethod::Jump));
	}
	if (!Player->GetActiveCameraComponent())
	{
		UE_LOG(LogGKitCameraDirectorCinematics, Warning,
			TEXT("Cinematic request from %s has no active Camera Cut at its starting position; playback continues with the current ViewTarget until Sequencer selects a camera."),
			*GetNameSafe(RequestOwner));
	}
	bCinematicStoppedDuringPlayCall = false;
	bCinematicPlayCallInProgress = true;
	Player->Play();
	const bool bStoppedDuringPlayCall = bCinematicStoppedDuringPlayCall;
	bCinematicPlayCallInProgress = false;
	// Play may synchronously finish or stop. Publish Started only for the still-current session.
	if (!bStoppedDuringPlayCall && ActiveCinematicSessionHandle == SessionHandle && SequencePlayer.Get() == Player)
	{
		OnCinematicStarted.Broadcast(SessionHandle);
		if (ActiveCinematicSessionHandle == SessionHandle && IsValid(Cue)) Cue->HandleSessionStarted(this, SessionHandle);
	}
	return SessionHandle;
}

bool AGKitCameraDirector::StopCinematic(const FGuid SessionHandle)
{
	if (!SessionHandle.IsValid() || SessionHandle != ActiveCinematicSessionHandle || bCinematicEnding) return false;
	bCinematicStopRequested = true;
	SequenceEndReason = EGKitCinematicEndReason::Cancelled;
	UMovieSceneSequencePlayer* Player = SequencePlayer.Get();
	if (Player) Player->Stop();
	if (ActiveCinematicSessionHandle == SessionHandle) FinalizeCinematicSession(EGKitCinematicEndReason::Cancelled);
	return true;
}

bool AGKitCameraDirector::SkipCinematic(const FGuid SessionHandle)
{
	if (!SessionHandle.IsValid() || SessionHandle != ActiveCinematicSessionHandle
		|| !bCinematicAllowSkip || bCinematicEnding) return false;
	bCinematicStopRequested = true;
	SequenceEndReason = EGKitCinematicEndReason::Skipped;
	UMovieSceneSequencePlayer* Player = SequencePlayer.Get();
	if (Player) Player->GoToEndAndStop();
	if (ActiveCinematicSessionHandle == SessionHandle) FinalizeCinematicSession(EGKitCinematicEndReason::Skipped);
	return true;
}

void AGKitCameraDirector::HandleSequenceFinished()
{
	if (!bCinematicStopRequested) SequenceEndReason = EGKitCinematicEndReason::Finished;
	FinalizeCinematicSession(SequenceEndReason);
}

void AGKitCameraDirector::HandleSequenceStopped()
{
	if (!ActiveCinematicSessionHandle.IsValid() || bCinematicEnding) return;
	if (bCinematicPlayCallInProgress) bCinematicStoppedDuringPlayCall = true;
	const FGuid ExpectedSession = ActiveCinematicSessionHandle;
	const TWeakObjectPtr<UMovieSceneSequencePlayer> ExpectedPlayer = SequencePlayer;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SequenceStopFallbackTimer);
		SequenceStopFallbackTimer = World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateWeakLambda(this, [this, ExpectedSession, ExpectedPlayer]()
			{
				HandleSequenceStoppedDeferred(ExpectedSession, ExpectedPlayer);
			}));
	}
	else HandleSequenceStoppedDeferred(ExpectedSession, ExpectedPlayer);
}

void AGKitCameraDirector::HandleSequenceStoppedDeferred(
	const FGuid ExpectedSession,
	const TWeakObjectPtr<UMovieSceneSequencePlayer> ExpectedPlayer)
{
	if (!ExpectedSession.IsValid() || ActiveCinematicSessionHandle != ExpectedSession
		|| !ExpectedPlayer.IsValid() || SequencePlayer.Get() != ExpectedPlayer.Get())
	{
		return;
	}
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SequenceStopFallbackTimer);
	SequenceStopFallbackTimer.Invalidate();
	FinalizeCinematicSession(SequenceEndReason);
}

void AGKitCameraDirector::HandleSequenceDestroyed(AActor*)
{
	bCinematicStopRequested = true;
	SequenceEndReason = EGKitCinematicEndReason::Interrupted;
	if (UMovieSceneSequencePlayer* Player = SequencePlayer.Get(); Player && Player->IsPlaying()) Player->Stop();
	if (ActiveCinematicSessionHandle.IsValid()) FinalizeCinematicSession(EGKitCinematicEndReason::Interrupted);
}

void AGKitCameraDirector::FinalizeCinematicSession(const EGKitCinematicEndReason Reason)
{
	if (!ActiveCinematicSessionHandle.IsValid() || bCinematicEnding) return;
	bCinematicEnding = true;
	const FGuid SessionHandle = ActiveCinematicSessionHandle;
	const bool bCommit = bCinematicCommitGameplayOutcome
		&& (Reason == EGKitCinematicEndReason::Finished || Reason == EGKitCinematicEndReason::Skipped);
	UGKitCinematicCueComponent* Cue = ActiveCinematicCue.Get();
	ALevelSequenceActor* Actor = SequenceActor.Get();
	ALevelSequenceActor* ActorToDestroy = bOwnsSequenceActor ? OwnedSequenceActor.Get() : nullptr;
	const int64 ExternalToken = SequenceExternalToken;
	const EGKitCameraReturnMode ReturnMode = SequenceReturnMode;
	const FGKitCameraTransition ExitTransition = SequenceExitTransition;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SequenceStopFallbackTimer);
	SequenceStopFallbackTimer.Invalidate();
	ClearSequenceBindings();
	if (!bOwnsSequenceActor && IsValid(Actor) && bHasSavedSequenceBindingOverrides)
	{
		if (Actor->BindingOverrides == TemporarySequenceBindingOverrides)
			Actor->BindingOverrides = SavedSequenceBindingOverrides;
		else
			UE_LOG(LogGKitCameraDirectorCinematics, Warning, TEXT("LevelSequenceActor %s changed its binding override object during the cue; preserving the external replacement."), *GetNameSafe(Actor));
	}
	SequenceExternalToken = 0;
	ActiveCinematicSessionHandle.Invalidate();
	ActiveCinematicCue.Reset();
	bCinematicAllowSkip = false;
	bCinematicCommitGameplayOutcome = false;
	bCinematicStopRequested = false;
	bCinematicPlayCallInProgress = false;
	bCinematicStoppedDuringPlayCall = false;
	bOwnsSequenceActor = false;
	bHasSavedSequenceBindingOverrides = false;
	OwnedSequenceActor = nullptr;
	SavedSequenceBindingOverrides = nullptr;
	TemporarySequenceBindingOverrides = nullptr;
	if (IsValid(Cue)) Cue->HandleSessionCleared(SessionHandle);
	if (ExternalToken != 0) EndExternalCameraControlWithTransition(ExternalToken, ReturnMode, ExitTransition);
	if (IsValid(ActorToDestroy)) ActorToDestroy->Destroy();
	// The old state, input tokens, ViewTarget takeover, and Cue handle are clear before callbacks.
	bCinematicEnding = false;
	if (bCommit)
	{
		if (IsValid(Cue)) Cue->HandleSessionCommit(SessionHandle, Reason);
		else OnCinematicCommitGameplayOutcome.Broadcast(SessionHandle, Reason);
	}
	if (IsValid(Cue)) Cue->HandleSessionEnded(SessionHandle, Reason);
	OnCinematicEnded.Broadcast(SessionHandle, Reason);
}

void AGKitCameraDirector::CleanupFailedCinematicPreparation(ALevelSequenceActor* Actor, const bool bOwnedActor,
	UMovieSceneBindingOverrides* OriginalOverrides, UMovieSceneBindingOverrides* TemporaryOverrides)
{
	if (!bOwnedActor && IsValid(Actor) && Actor->BindingOverrides == TemporaryOverrides)
		Actor->BindingOverrides = OriginalOverrides;
	if (bOwnedActor && IsValid(Actor)) Actor->Destroy();
}

void AGKitCameraDirector::ClearSequenceBindings()
{
	if (UMovieSceneSequencePlayer* Player = SequencePlayer.Get())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		Player->OnStop.RemoveDynamic(this, &ThisClass::HandleSequenceStopped);
	}
	if (ALevelSequenceActor* Actor = SequenceActor.Get()) Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleSequenceDestroyed);
	SequencePlayer.Reset();
	SequenceActor.Reset();
}
