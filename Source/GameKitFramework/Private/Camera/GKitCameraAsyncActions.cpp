#include "Camera/GKitCameraAsyncActions.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Camera/GKitMoveCameraAsyncAction.h"
#include "Components/ActorComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Input/GKitInputRouterComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraAsyncActions, Log, All);

namespace
{
	AActor* ResolveContextActor(UObject* WorldContextObject)
	{
		if (AActor* Actor = Cast<AActor>(WorldContextObject)) return Actor;
		if (UActorComponent* Component = Cast<UActorComponent>(WorldContextObject)) return Component->GetOwner();
		return nullptr;
	}

	APlayerController* ResolveAsyncController(UObject* WorldContextObject, APlayerController* ExplicitController, UWorld*& OutWorld)
	{
		OutWorld = GEngine && IsValid(WorldContextObject)
			? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
			: (IsValid(ExplicitController) ? ExplicitController->GetWorld() : nullptr);
		if (!OutWorld) return nullptr;

		if (IsValid(ExplicitController))
		{
			return ExplicitController->IsLocalController() && ExplicitController->GetWorld() == OutWorld
				? ExplicitController : nullptr;
		}

		if (APlayerController* ContextController = Cast<APlayerController>(WorldContextObject))
		{
			return ContextController->IsLocalController() ? ContextController : nullptr;
		}
		AActor* ContextActor = ResolveContextActor(WorldContextObject);
		if (APawn* ContextPawn = Cast<APawn>(ContextActor))
		{
			if (APlayerController* PawnController = Cast<APlayerController>(ContextPawn->GetController());
				IsValid(PawnController) && PawnController->IsLocalController())
			{
				return PawnController;
			}
		}

		APlayerController* UniqueLocalController = nullptr;
		int32 LocalControllerCount = 0;
		for (FConstPlayerControllerIterator It = OutWorld->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Candidate = It->Get();
			if (IsValid(Candidate) && Candidate->IsLocalController())
			{
				UniqueLocalController = Candidate;
				++LocalControllerCount;
			}
		}
		return LocalControllerCount == 1 ? UniqueLocalController : nullptr;
	}

	AGKitCameraDirector* ResolveAsyncDirector(UObject* WorldContextObject, APlayerController* ExplicitController,
		APlayerController*& OutController)
	{
		UWorld* World = nullptr;
		OutController = ResolveAsyncController(WorldContextObject, ExplicitController, World);
		if (!IsValid(OutController) || !World) return nullptr;
		return Cast<AGKitCameraDirector>(OutController->PlayerCameraManager);
	}
}

UGKitPlayCameraShotAsyncAction* UGKitPlayCameraShotAsyncAction::PlayCameraShotAsync(
	UObject* WorldContextObject, const FGKitCameraShotOptions& Options,
	const bool bInBlockCameraInput, const bool bInBlockGameplayInput, const bool bInBlockInteractionInput,
	APlayerController* PlayerController)
{
	UGKitPlayCameraShotAsyncAction* Action = NewObject<UGKitPlayCameraShotAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->RequestedController = PlayerController;
	Action->ShotOptions = Options;
	Action->bBlockCameraInput = bInBlockCameraInput;
	Action->bBlockGameplayInput = bInBlockGameplayInput;
	Action->bBlockInteractionInput = bInBlockInteractionInput;
	return Action;
}

void UGKitPlayCameraShotAsyncAction::Activate()
{
	APlayerController* Controller = nullptr;
	AGKitCameraDirector* ResolvedDirector = ResolveAsyncDirector(WorldContext.Get(), RequestedController.Get(), Controller);
	if (!IsValid(ResolvedDirector))
	{
		UE_LOG(LogGKitCameraAsyncActions, Warning,
			TEXT("Play Camera Shot could not resolve one local PlayerController using GKit Camera Director."));
		Fail();
		return;
	}
	const bool bNeedsInputPolicy = bBlockCameraInput || bBlockGameplayInput || bBlockInteractionInput;
	UGKitInputRouterComponent* Router = Controller->FindComponentByClass<UGKitInputRouterComponent>();
	if (bNeedsInputPolicy && !IsValid(Router))
	{
		UE_LOG(LogGKitCameraAsyncActions, Warning,
			TEXT("Play Camera Shot requested an Input Policy but the resolved PlayerController has no GKit Input Router."));
		Fail();
		return;
	}

	Director = ResolvedDirector;
	ActiveController = Controller;
	InputRouter = Router;
	if (bNeedsInputPolicy)
	{
		InputPolicyOwner = FGuid::NewGuid();
		Router->SetInputPolicy(InputPolicyOwner, bBlockCameraInput, bBlockGameplayInput, bBlockInteractionInput);
	}
	ContextActor = ResolveContextActor(WorldContext.Get());
	bContextActorRequired = IsValid(ContextActor.Get());
	RegisterWithGameInstance(IsValid(WorldContext.Get()) ? WorldContext.Get() : Controller);
	ResolvedDirector->OnCameraShotActivated.AddUniqueDynamic(this, &ThisClass::HandleShotActivated);
	ResolvedDirector->OnCameraShotEnded.AddUniqueDynamic(this, &ThisClass::HandleShotEnded);
	if (AActor* OwnerActor = ContextActor.Get()) OwnerActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	Controller->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	bCallingPlay = true;
	const FGuid NewHandle = ResolvedDirector->PlayCameraShot(ShotOptions);
	bCallingPlay = false;
	if (!NewHandle.IsValid())
	{
		Fail();
		return;
	}
	RequestHandle = NewHandle;
	if (bTerminal) return;
	if (bOwnerEndedDuringPlay || (bContextActorRequired && !ContextActor.IsValid()) || !ActiveController.IsValid())
	{
		if (!Stop()) Fail();
		return;
	}
	ProcessPendingEvents();
}

bool UGKitPlayCameraShotAsyncAction::Stop()
{
	return !bTerminal && RequestHandle.IsValid() && Director.IsValid()
		? Director->StopCameraShot(RequestHandle) : false;
}

void UGKitPlayCameraShotAsyncAction::HandleShotActivated(const FGuid Handle)
{
	FQueuedShotEvent Event;
	Event.Handle = Handle;
	Event.bActivated = true;
	QueueEvent(Event);
}

void UGKitPlayCameraShotAsyncAction::HandleShotEnded(const FGuid Handle, const EGKitCameraShotEndReason Reason)
{
	FQueuedShotEvent Event;
	Event.Handle = Handle;
	Event.EndReason = Reason;
	QueueEvent(Event);
}

void UGKitPlayCameraShotAsyncAction::HandleOwningActorEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (Actor != ContextActor.Get() && Actor != ActiveController.Get()) return;
	if (bCallingPlay)
	{
		bOwnerEndedDuringPlay = true;
		return;
	}
	if (RequestHandle.IsValid()) Stop();
	else Fail();
}

void UGKitPlayCameraShotAsyncAction::QueueEvent(const FQueuedShotEvent& Event)
{
	if (bTerminal) return;
	PendingEvents.Add(Event);
	ProcessPendingEvents();
}

void UGKitPlayCameraShotAsyncAction::ProcessPendingEvents()
{
	if (bCallingPlay || bProcessingEvents || bTerminal || !RequestHandle.IsValid()) return;
	bProcessingEvents = true;
	while (!PendingEvents.IsEmpty() && !bTerminal)
	{
		const FQueuedShotEvent Event = PendingEvents[0];
		PendingEvents.RemoveAt(0, 1, EAllowShrinking::No);
		if (Event.Handle == RequestHandle) ProcessQueuedEvent(Event);
	}
	bProcessingEvents = false;
	if (bTerminal) PendingEvents.Reset();
}

void UGKitPlayCameraShotAsyncAction::ProcessQueuedEvent(const FQueuedShotEvent& Event)
{
	if (Event.bActivated)
	{
		if (!bActivationSent)
		{
			bActivationSent = true;
			Activated.Broadcast(RequestHandle);
		}
		return;
	}

	bTerminal = true;
	switch (Event.EndReason)
	{
	case EGKitCameraShotEndReason::Completed: Completed.Broadcast(RequestHandle); break;
	case EGKitCameraShotEndReason::Stopped: Stopped.Broadcast(RequestHandle); break;
	case EGKitCameraShotEndReason::Interrupted: Interrupted.Broadcast(RequestHandle); break;
	default: Interrupted.Broadcast(RequestHandle); break;
	}
	Finish();
}

void UGKitPlayCameraShotAsyncAction::Fail()
{
	if (bTerminal) return;
	bTerminal = true;
	Failed.Broadcast();
	Finish();
}

void UGKitPlayCameraShotAsyncAction::Finish()
{
	if (AGKitCameraDirector* ResolvedDirector = Director.Get())
	{
		ResolvedDirector->OnCameraShotActivated.RemoveDynamic(this, &ThisClass::HandleShotActivated);
		ResolvedDirector->OnCameraShotEnded.RemoveDynamic(this, &ThisClass::HandleShotEnded);
	}
	if (AActor* OwnerActor = ContextActor.Get()) OwnerActor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	if (APlayerController* Controller = ActiveController.Get()) Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	if (UGKitInputRouterComponent* Router = InputRouter.Get(); Router && InputPolicyOwner.IsValid())
		Router->ClearInputPolicy(InputPolicyOwner);
	InputPolicyOwner.Invalidate();
	InputRouter.Reset();
	Director.Reset();
	ContextActor.Reset();
	ActiveController.Reset();
	bContextActorRequired = false;
	bOwnerEndedDuringPlay = false;
	PendingEvents.Reset();
	SetReadyToDestroy();
}

UGKitPlayCinematicAsyncAction* UGKitPlayCinematicAsyncAction::PlayCinematicAsync(
	UObject* WorldContextObject, const FGKitCinematicOptions& Options,
	const bool bInBlockCameraInput, const bool bInBlockGameplayInput, const bool bInBlockInteractionInput,
	const bool bInEnableCinematicSkipInput, APlayerController* PlayerController)
{
	UGKitPlayCinematicAsyncAction* Action = NewObject<UGKitPlayCinematicAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->RequestedController = PlayerController;
	Action->CinematicOptions = Options;
	Action->bBlockCameraInput = bInBlockCameraInput;
	Action->bBlockGameplayInput = bInBlockGameplayInput;
	Action->bBlockInteractionInput = bInBlockInteractionInput;
	Action->bEnableCinematicSkipInput = bInEnableCinematicSkipInput;
	return Action;
}

void UGKitPlayCinematicAsyncAction::Activate()
{
	APlayerController* Controller = nullptr;
	AGKitCameraDirector* ResolvedDirector = ResolveAsyncDirector(WorldContext.Get(), RequestedController.Get(), Controller);
	if (!IsValid(ResolvedDirector))
	{
		UE_LOG(LogGKitCameraAsyncActions, Warning,
			TEXT("Play Cinematic could not resolve one local PlayerController using GKit Camera Director."));
		Fail();
		return;
	}
	const bool bNeedsInputPolicy = bBlockCameraInput || bBlockGameplayInput || bBlockInteractionInput;
	const bool bNeedsSkipInput = bEnableCinematicSkipInput && CinematicOptions.bAllowSkip;
	UGKitInputRouterComponent* Router = Controller->FindComponentByClass<UGKitInputRouterComponent>();
	if ((bNeedsInputPolicy || bNeedsSkipInput) && !IsValid(Router))
	{
		UE_LOG(LogGKitCameraAsyncActions, Warning,
			TEXT("Play Cinematic requested Input Policy or Skip input but the resolved PlayerController has no GKit Input Router."));
		Fail();
		return;
	}

	Director = ResolvedDirector;
	ActiveController = Controller;
	InputRouter = Router;
	if (bNeedsInputPolicy || bNeedsSkipInput)
	{
		InputPolicyOwner = FGuid::NewGuid();
		if (bNeedsInputPolicy) Router->SetInputPolicy(InputPolicyOwner,
			bBlockCameraInput, bBlockGameplayInput, bBlockInteractionInput);
		if (bNeedsSkipInput) Router->SetCinematicInputEnabled(InputPolicyOwner, true);
	}
	ContextActor = ResolveContextActor(WorldContext.Get());
	bContextActorRequired = IsValid(ContextActor.Get());
	RegisterWithGameInstance(IsValid(WorldContext.Get()) ? WorldContext.Get() : Controller);
	ResolvedDirector->OnCinematicStarted.AddUniqueDynamic(this, &ThisClass::HandleCinematicStarted);
	ResolvedDirector->OnCinematicCommitGameplayOutcome.AddUniqueDynamic(this, &ThisClass::HandleCinematicCommit);
	ResolvedDirector->OnCinematicEnded.AddUniqueDynamic(this, &ThisClass::HandleCinematicEnded);
	if (bNeedsSkipInput) Router->OnCinematicSkipInputRequested.AddUniqueDynamic(this, &ThisClass::HandleCinematicSkipInputRequested);
	if (AActor* OwnerActor = ContextActor.Get()) OwnerActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	Controller->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	bCallingPlay = true;
	const FGuid NewHandle = ResolvedDirector->PlayCinematic(CinematicOptions);
	bCallingPlay = false;
	if (!NewHandle.IsValid())
	{
		Fail();
		return;
	}
	SessionHandle = NewHandle;
	if (bTerminal) return;
	if (bOwnerEndedDuringPlay || (bContextActorRequired && !ContextActor.IsValid()) || !ActiveController.IsValid())
	{
		if (!Stop()) Fail();
		return;
	}
	ProcessPendingEvents();
}

bool UGKitPlayCinematicAsyncAction::Stop()
{
	return !bTerminal && SessionHandle.IsValid() && Director.IsValid()
		? Director->StopCinematic(SessionHandle) : false;
}

bool UGKitPlayCinematicAsyncAction::Skip()
{
	return !bTerminal && SessionHandle.IsValid() && Director.IsValid()
		? Director->SkipCinematic(SessionHandle) : false;
}

void UGKitPlayCinematicAsyncAction::HandleCinematicStarted(const FGuid Handle)
{
	FQueuedCinematicEvent Event;
	Event.Handle = Handle;
	Event.Type = EQueuedCinematicEvent::Started;
	QueueEvent(Event);
}

void UGKitPlayCinematicAsyncAction::HandleCinematicCommit(const FGuid Handle, const EGKitCinematicEndReason Reason)
{
	FQueuedCinematicEvent Event;
	Event.Handle = Handle;
	Event.Type = EQueuedCinematicEvent::Commit;
	Event.EndReason = Reason;
	QueueEvent(Event);
}

void UGKitPlayCinematicAsyncAction::HandleCinematicEnded(const FGuid Handle, const EGKitCinematicEndReason Reason)
{
	FQueuedCinematicEvent Event;
	Event.Handle = Handle;
	Event.Type = EQueuedCinematicEvent::Ended;
	Event.EndReason = Reason;
	QueueEvent(Event);
}

void UGKitPlayCinematicAsyncAction::HandleCinematicSkipInputRequested()
{
	Skip();
}

void UGKitPlayCinematicAsyncAction::HandleOwningActorEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (Actor != ContextActor.Get() && Actor != ActiveController.Get()) return;
	if (bCallingPlay)
	{
		bOwnerEndedDuringPlay = true;
		return;
	}
	if (SessionHandle.IsValid()) Stop();
	else Fail();
}

void UGKitPlayCinematicAsyncAction::QueueEvent(const FQueuedCinematicEvent& Event)
{
	if (bTerminal) return;
	PendingEvents.Add(Event);
	ProcessPendingEvents();
}

void UGKitPlayCinematicAsyncAction::ProcessPendingEvents()
{
	if (bCallingPlay || bProcessingEvents || bTerminal || !SessionHandle.IsValid()) return;
	bProcessingEvents = true;
	while (!PendingEvents.IsEmpty() && !bTerminal)
	{
		const FQueuedCinematicEvent Event = PendingEvents[0];
		PendingEvents.RemoveAt(0, 1, EAllowShrinking::No);
		if (Event.Handle == SessionHandle) ProcessQueuedEvent(Event);
	}
	bProcessingEvents = false;
	if (bTerminal) PendingEvents.Reset();
}

void UGKitPlayCinematicAsyncAction::ProcessQueuedEvent(const FQueuedCinematicEvent& Event)
{
	switch (Event.Type)
	{
	case EQueuedCinematicEvent::Started:
		if (!bStartedSent)
		{
			bStartedSent = true;
			Started.Broadcast(SessionHandle);
		}
		return;
	case EQueuedCinematicEvent::Commit:
		// A commit callback may immediately start another sequence. Release this session's
		// optional input scope first so the next session never overlaps its tokens.
		if (UGKitInputRouterComponent* Router = InputRouter.Get(); Router && InputPolicyOwner.IsValid())
			Router->ClearInputPolicy(InputPolicyOwner);
		InputPolicyOwner.Invalidate();
		CommitGameplayOutcome.Broadcast(SessionHandle);
		return;
	case EQueuedCinematicEvent::Ended:
		bTerminal = true;
		switch (Event.EndReason)
		{
		case EGKitCinematicEndReason::Finished: Finished.Broadcast(SessionHandle); break;
		case EGKitCinematicEndReason::Skipped: Skipped.Broadcast(SessionHandle); break;
		case EGKitCinematicEndReason::Cancelled: Cancelled.Broadcast(SessionHandle); break;
		case EGKitCinematicEndReason::Interrupted: Interrupted.Broadcast(SessionHandle); break;
		default: Interrupted.Broadcast(SessionHandle); break;
		}
		Finish();
		return;
	default:
		return;
	}
}

void UGKitPlayCinematicAsyncAction::Fail()
{
	if (bTerminal) return;
	bTerminal = true;
	Failed.Broadcast();
	Finish();
}

void UGKitPlayCinematicAsyncAction::Finish()
{
	if (AGKitCameraDirector* ResolvedDirector = Director.Get())
	{
		ResolvedDirector->OnCinematicStarted.RemoveDynamic(this, &ThisClass::HandleCinematicStarted);
		ResolvedDirector->OnCinematicCommitGameplayOutcome.RemoveDynamic(this, &ThisClass::HandleCinematicCommit);
		ResolvedDirector->OnCinematicEnded.RemoveDynamic(this, &ThisClass::HandleCinematicEnded);
	}
	if (UGKitInputRouterComponent* Router = InputRouter.Get())
	{
		Router->OnCinematicSkipInputRequested.RemoveDynamic(this, &ThisClass::HandleCinematicSkipInputRequested);
		if (InputPolicyOwner.IsValid()) Router->ClearInputPolicy(InputPolicyOwner);
	}
	InputPolicyOwner.Invalidate();
	InputRouter.Reset();
	if (AActor* OwnerActor = ContextActor.Get()) OwnerActor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	if (APlayerController* Controller = ActiveController.Get()) Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleOwningActorEndPlay);
	Director.Reset();
	ContextActor.Reset();
	ActiveController.Reset();
	bContextActorRequired = false;
	bOwnerEndedDuringPlay = false;
	PendingEvents.Reset();
	SetReadyToDestroy();
}

UGKitMoveCameraAsyncAction* UGKitMoveCameraAsyncAction::MoveCameraToTransform(
	UObject* WorldContextObject, const FGuid InCameraHandle, const FTransform WorldTransform,
	const float InDuration, const EViewTargetBlendFunction InEasing, const float InBlendExponent,
	APlayerController* PlayerController)
{
	UGKitMoveCameraAsyncAction* Action = NewObject<UGKitMoveCameraAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->RequestedController = PlayerController;
	Action->CameraHandle = InCameraHandle;
	Action->TargetTransform = WorldTransform;
	Action->Duration = InDuration;
	Action->Easing = InEasing;
	Action->BlendExponent = InBlendExponent;
	return Action;
}

UGKitMoveCameraAsyncAction* UGKitMoveCameraAsyncAction::MoveRigAnchorToTransform(
	UObject* WorldContextObject, const FGuid InCameraHandle, const FTransform WorldAnchorTransform,
	const float InDuration, const EViewTargetBlendFunction InEasing, const float InBlendExponent,
	APlayerController* PlayerController)
{
	UGKitMoveCameraAsyncAction* Action = NewObject<UGKitMoveCameraAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->RequestedController = PlayerController;
	Action->CameraHandle = InCameraHandle;
	Action->TargetTransform = WorldAnchorTransform;
	Action->Duration = InDuration;
	Action->Easing = InEasing;
	Action->BlendExponent = InBlendExponent;
	Action->bMoveRigAnchor = true;
	return Action;
}

void UGKitMoveCameraAsyncAction::Activate()
{
	if (!CameraHandle.IsValid() || TargetTransform.ContainsNaN()
		|| !FMath::IsFinite(Duration) || !FMath::IsFinite(BlendExponent))
	{
		Fail();
		return;
	}
	Duration = FMath::Max(0.0f, Duration);
	BlendExponent = FMath::Max(0.0f, BlendExponent);

	APlayerController* Controller = nullptr;
	AGKitCameraDirector* ResolvedDirector = ResolveAsyncDirector(WorldContext.Get(), RequestedController.Get(), Controller);
	if (!IsValid(ResolvedDirector) || !IsValid(Controller))
	{
		UE_LOG(LogGKitCameraAsyncActions, Warning,
			TEXT("Move Camera could not resolve one local PlayerController using GKit Camera Director."));
		Fail();
		return;
	}
	AActor* CreatedSource = ResolvedDirector->GetCreatedCameraSource(CameraHandle);
	if (!IsValid(CreatedSource) || CreatedSource->GetWorld() != Controller->GetWorld())
	{
		Fail();
		return;
	}

	if (bMoveRigAnchor)
	{
		UGKitCameraOperatorComponent* Operator = ResolvedDirector->GetCreatedCameraOperator(CameraHandle);
		UGKitCameraTrackingComponent* CreatedAnchor = IsValid(Operator) ? Operator->GetAnchor() : nullptr;
		if (!IsValid(Operator) || !IsValid(CreatedAnchor))
		{
			UE_LOG(LogGKitCameraAsyncActions, Warning,
				TEXT("Move Rig Anchor To Transform requires a created GKit rig with an Anchor tracking component."));
			Fail();
			return;
		}
		Anchor = CreatedAnchor;
		// Move from the currently resolved visual anchor point, removing authored
		// Position Offset so DampedTrack applies it once after the target is replaced.
		StartTransform = CreatedAnchor->GetMoveStartWorldTransform();
	}
	else
	{
		if (IsValid(ResolvedDirector->GetCreatedCameraOperator(CameraHandle)))
		{
			UE_LOG(LogGKitCameraAsyncActions, Warning,
				TEXT("Move Camera To Transform only moves a Simple CameraActor; use Move Rig Anchor To Transform for a GKit rig."));
			Fail();
			return;
		}
		StartTransform = CreatedSource->GetActorTransform();
	}
	if (StartTransform.ContainsNaN())
	{
		Fail();
		return;
	}

	WorldContext = WorldContext.Get();
	ContextActor = ResolveContextActor(WorldContext.Get());
	bContextActorRequired = IsValid(ContextActor.Get());
	ActiveController = Controller;
	Director = ResolvedDirector;
	Source = CreatedSource;
	UWorld* World = CreatedSource->GetWorld();
	StartTimeSeconds = World->GetTimeSeconds();
	RegisterWithGameInstance(IsValid(WorldContext.Get()) ? WorldContext.Get() : Controller);
	if (AActor* Context = ContextActor.Get()) Context->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleSourceEndPlay);
	CreatedSource->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleSourceEndPlay);
	Controller->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleSourceEndPlay);
	ResolvedDirector->RegisterCameraMove(CameraHandle, this);

	// A replaced movement's cancellation output can reenter Blueprint and release this resource.
	if (bTerminal || !IsValid(ResolvedDirector->GetCreatedCameraSource(CameraHandle)))
	{
		if (!bTerminal) Fail();
		return;
	}
	if (Duration <= 0.0f)
	{
		if (ApplyMovement(1.0f)) FinishCompleted();
		else Fail();
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickMovement));
}

bool UGKitMoveCameraAsyncAction::Cancel()
{
	if (bTerminal) return false;
	FinishCancelled();
	return true;
}

void UGKitMoveCameraAsyncAction::HandleSourceEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (Actor == Source.Get() || Actor == ContextActor.Get() || Actor == ActiveController.Get())
		Cancel();
}

void UGKitMoveCameraAsyncAction::TickMovement()
{
	if (bTerminal) return;
	UWorld* World = Source.IsValid() ? Source->GetWorld() : nullptr;
	if (!World || !Director.IsValid() || !ActiveController.IsValid()
		|| !IsValid(Director->GetCreatedCameraSource(CameraHandle)))
	{
		FinishCancelled();
		return;
	}
	const float LinearAlpha = FMath::Clamp(
		static_cast<float>((World->GetTimeSeconds() - StartTimeSeconds) / Duration), 0.0f, 1.0f);
	FViewTargetTransitionParams EasingParams;
	EasingParams.BlendFunction = Easing;
	EasingParams.BlendExp = BlendExponent;
	if (!ApplyMovement(EasingParams.GetBlendAlpha(LinearAlpha)))
	{
		FinishCancelled();
		return;
	}
	if (LinearAlpha >= 1.0f)
	{
		FinishCompleted();
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickMovement));
}

bool UGKitMoveCameraAsyncAction::ApplyMovement(const float Alpha)
{
	if (!FMath::IsFinite(Alpha) || !Director.IsValid()) return false;
	const FQuat Rotation = FQuat::Slerp(StartTransform.GetRotation(), TargetTransform.GetRotation(), Alpha).GetNormalized();
	const FTransform Transform(
		Rotation,
		FMath::Lerp(StartTransform.GetLocation(), TargetTransform.GetLocation(), Alpha),
		FMath::Lerp(StartTransform.GetScale3D(), TargetTransform.GetScale3D(), Alpha));
	if (Transform.ContainsNaN()) return false;
	if (bMoveRigAnchor)
	{
		if (!Anchor.IsValid()) return false;
		FGKitCameraTarget Target;
		Target.bUseWorldTransform = true;
		Target.WorldTransform = Transform;
		return Director->SetCameraAnchor(CameraHandle, Target, false);
	}
	return Director->SetSimpleCameraWorldTransform(CameraHandle, Transform);
}

void UGKitMoveCameraAsyncAction::FinishCompleted()
{
	if (bTerminal) return;
	bTerminal = true;
	const FGuid Handle = CameraHandle;
	Finish();
	Completed.Broadcast(Handle);
	SetReadyToDestroy();
}

void UGKitMoveCameraAsyncAction::FinishCancelled()
{
	if (bTerminal) return;
	bTerminal = true;
	const FGuid Handle = CameraHandle;
	Finish();
	Cancelled.Broadcast(Handle);
	SetReadyToDestroy();
}

void UGKitMoveCameraAsyncAction::Fail()
{
	if (bTerminal) return;
	bTerminal = true;
	Finish();
	Failed.Broadcast();
	SetReadyToDestroy();
}

void UGKitMoveCameraAsyncAction::Finish()
{
	if (AGKitCameraDirector* ResolvedDirector = Director.Get())
		ResolvedDirector->UnregisterCameraMove(CameraHandle, this);
	if (AActor* Context = ContextActor.Get()) Context->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
	if (AActor* CreatedSource = Source.Get()) CreatedSource->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
	if (APlayerController* Controller = ActiveController.Get()) Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
	Anchor.Reset();
	Source.Reset();
	ContextActor.Reset();
	ActiveController.Reset();
	Director.Reset();
	WorldContext.Reset();
}
