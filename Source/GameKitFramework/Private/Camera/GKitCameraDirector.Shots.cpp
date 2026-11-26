#include "Camera/GKitCameraDirector.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraDirectorShots, Log, All);

FGuid AGKitCameraDirector::PlayCameraShot(const FGKitCameraShotOptions& Options)
{
	if (bEnding || !LocalController()) return FGuid();
	const bool bHasSource = IsValid(Options.CameraSource);
	TSubclassOf<AActor> ResolvedRigClass = Options.RigClass;
	if (!bHasSource && !ResolvedRigClass) ResolvedRigClass = DefaultCinematicRigClass;
	const bool bHasRigClass = ResolvedRigClass != nullptr;
	if ((bHasSource && bHasRigClass) || (!bHasSource && !bHasRigClass) || (Options.CameraComponent && !bHasSource)
		|| (!Options.bHoldUntilReleased && (!FMath::IsFinite(Options.HoldDuration) || Options.HoldDuration <= 0.0f)))
	{
		UE_LOG(LogGKitCameraDirectorShots, Warning,
			TEXT("Camera Shot requires either Camera Source or Rig Class (or a configured Default Cinematic Rig Class), a Camera Component owned by that source, and a positive finite hold duration unless Hold Until Released is enabled."));
		return FGuid();
	}

	const FGuid Handle = bHasSource
		? UseCamera(Options.CameraSource, Options.CameraComponent, Options.Activation, Options.EntryTransition)
		: CreateCamera(ResolvedRigClass, Options.Activation, Options.EntryTransition);
	// UseCamera/CreateCamera resolve immediately and can publish transition callbacks. A
	// callback may release this just-created request before its shot-owned state exists.
	if (!Handle.IsValid() || !Requests.Contains(Handle)) return FGuid();

	FCameraShotState State;
	State.Handle = Handle;
	State.ExitTransition = Options.ExitTransition;
	State.ReturnMode = Options.ReturnMode;
	State.RemainingHoldSeconds = Options.bHoldUntilReleased ? 0.0 : FMath::Max(0.0, static_cast<double>(Options.HoldDuration));
	State.bHoldUntilReleased = Options.bHoldUntilReleased;
	CameraShots.Add(Handle, State);
	return Handle;
}

bool AGKitCameraDirector::StopCameraShot(const FGuid Handle)
{
	const FCameraShotState* Existing = CameraShots.Find(Handle);
	if (!Existing) return false;
	const FGKitCameraTransition ExitTransition = Existing->ExitTransition;
	const EGKitCameraReturnMode ReturnMode = Existing->ReturnMode;
	return ReleaseCamera(Handle, ExitTransition, ReturnMode);
}

void AGKitCameraDirector::FlushCameraShotEndEvents()
{
	if (bBroadcastingShotEndEvents || bResolvingView || bDeferringShotEndEvents) return;
	bBroadcastingShotEndEvents = true;
	while (!PendingCameraShotEndEvents.IsEmpty())
	{
		TArray<TPair<FGuid, EGKitCameraShotEndReason>> Events = MoveTemp(PendingCameraShotEndEvents);
		PendingCameraShotEndEvents.Reset();
		for (const TPair<FGuid, EGKitCameraShotEndReason>& Event : Events)
		{
			OnCameraShotEnded.Broadcast(Event.Key, Event.Value);
		}
	}
	bBroadcastingShotEndEvents = false;
}
