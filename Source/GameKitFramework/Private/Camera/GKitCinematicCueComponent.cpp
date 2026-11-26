#include "Camera/GKitCinematicCueComponent.h"

#include "Camera/GKitCameraDirector.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequenceActor.h"
#include "LevelSequence.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCinematicCue, Log, All);

FGuid UGKitCinematicCueComponent::Play(APlayerController* PlayerController)
{
	if (ActiveSessionHandle.IsValid()) return ActiveSessionHandle;
	if (!IsValid(PlayerController) && GetOwner())
	{
		if (APawn* Pawn = Cast<APawn>(GetOwner())) PlayerController = Cast<APlayerController>(Pawn->GetController());
	}
	if (!IsValid(PlayerController) && GetWorld())
	{
		APlayerController* UniqueLocalController = nullptr;
		int32 LocalControllerCount = 0;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Candidate = It->Get();
			if (IsValid(Candidate) && Candidate->IsLocalController())
			{
				UniqueLocalController = Candidate;
				++LocalControllerCount;
			}
		}
		if (LocalControllerCount == 1)
		{
			PlayerController = UniqueLocalController;
		}
		else if (LocalControllerCount > 1)
		{
			UE_LOG(LogGKitCinematicCue, Warning,
				TEXT("Cinematic Cue on %s has no explicit local PlayerController and the world has %d local controllers; playback was rejected as ambiguous."),
				*GetNameSafe(GetOwner()), LocalControllerCount);
			return FGuid();
		}
	}
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || PlayerController->GetWorld() != GetWorld())
	{
		UE_LOG(LogGKitCinematicCue, Warning, TEXT("Cinematic Cue on %s needs an explicit or uniquely resolved local PlayerController in the same world."), *GetNameSafe(GetOwner()));
		return FGuid();
	}
	AGKitCameraDirector* Director = IsValid(PlayerController)
		? Cast<AGKitCameraDirector>(PlayerController->PlayerCameraManager) : nullptr;
	if (!IsValid(Director))
	{
		UE_LOG(LogGKitCinematicCue, Warning, TEXT("Cinematic Cue on %s needs a local PlayerController using GKit Camera Director."), *GetNameSafe(GetOwner()));
		return FGuid();
	}
	return Director->PlayCinematicCue(this);
}

bool UGKitCinematicCueComponent::Stop()
{
	return ActiveDirector.IsValid() && ActiveSessionHandle.IsValid()
		? ActiveDirector->StopCinematic(ActiveSessionHandle) : false;
}

bool UGKitCinematicCueComponent::Skip()
{
	return ActiveDirector.IsValid() && ActiveSessionHandle.IsValid()
		? ActiveDirector->SkipCinematic(ActiveSessionHandle) : false;
}

void UGKitCinematicCueComponent::HandleSessionStarted(AGKitCameraDirector* Director, const FGuid SessionHandle)
{
	if (ActiveSessionHandle != SessionHandle) return;
	ActiveDirector = Director;
	OnStarted.Broadcast(SessionHandle);
}

void UGKitCinematicCueComponent::HandleSessionPrepared(AGKitCameraDirector* Director, const FGuid SessionHandle)
{
	ActiveDirector = Director;
	ActiveSessionHandle = SessionHandle;
}

void UGKitCinematicCueComponent::HandleSessionCleared(const FGuid SessionHandle)
{
	if (ActiveSessionHandle != SessionHandle) return;
	ActiveSessionHandle.Invalidate();
	ActiveDirector.Reset();
}

void UGKitCinematicCueComponent::HandleSessionCommit(const FGuid SessionHandle, const EGKitCinematicEndReason Reason)
{
	OnCommitGameplayOutcome.Broadcast(SessionHandle, Reason);
}

void UGKitCinematicCueComponent::HandleSessionEnded(const FGuid SessionHandle, const EGKitCinematicEndReason Reason)
{
	OnEnded.Broadcast(SessionHandle, Reason);
}

void UGKitCinematicCueComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ActiveDirector.IsValid() && ActiveSessionHandle.IsValid()) ActiveDirector->StopCinematic(ActiveSessionHandle);
	Super::EndPlay(EndPlayReason);
}
