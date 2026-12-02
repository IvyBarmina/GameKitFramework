#include "Camera/GKitCameraDirector.h"

#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/GKitCinematicCueComponent.h"
#include "Camera/GKitMoveCameraAsyncAction.h"
#include "Camera/GKitCameraRigActor.h"
#include "Camera/GKitCameraSyncComponent.h"
#include "Camera/GKitPawnCameraSourceComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Camera/GKitSpringArmComponent.h"
#include "Camera/GKitCameraConstraintsComposerComponent.h"
#include "Camera/GKitCameraUtils.h"
#include "Camera/GKitCameraDiagnostics.h"
#include "DisplayDebugHelpers.h"
#include "CoreGlobals.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h"
#include "WorldPartition/WorldPartition.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraDirector, Log, All);

namespace
{
	void LogFallbackRigSpawn(const TCHAR* Context, const TCHAR* Reason, AActor* Pawn,
		AActor* PreviousBaseSource, AActor* Rig,
		UGKitCameraOperatorComponent* Operator, UCameraComponent* Camera)
	{
		if (!GKitCameraDiagnostics::IsLifecycleLoggingEnabled()) return;
		UE_LOG(LogGKitCameraDirector, Log,
			TEXT("[Lifecycle][Frame=%llu] GameplayFallbackSpawn Context=%s Reason=%s Pawn=%s(%p) PreviousBase=%s(%p) Rig=%s(%p) Operator=%s(%p) Camera=%s(%p)"),
			static_cast<unsigned long long>(GFrameCounter), Context, Reason,
			*GetNameSafe(Pawn), static_cast<const void*>(Pawn),
			*GetNameSafe(PreviousBaseSource), static_cast<const void*>(PreviousBaseSource),
			*GetNameSafe(Rig), static_cast<const void*>(Rig),
			*GetNameSafe(Operator), static_cast<const void*>(Operator),
			*GetNameSafe(Camera), static_cast<const void*>(Camera));
	}
}

APlayerController* AGKitCameraDirector::LocalController() const
{
	return IsValid(PCOwner) && PCOwner->IsLocalController() ? PCOwner : nullptr;
}

AController* AGKitCameraDirector::GetOwningController() const
{
	return LocalController();
}

UGKitCameraOperatorComponent* AGKitCameraDirector::FindOperator(AActor* Source) const
{
	if (!IsValid(Source)) return nullptr;
	const bool bHadCachedOperator = Operators.Contains(Source);
	auto BeginReconstructionGrace = [this, Source]()
	{
		if (OperatorReconstructionGraceFrames.Contains(Source)) return;
		const uint64 GraceUntilFrame = GFrameCounter + 2;
		OperatorReconstructionGraceFrames.Add(Source, GraceUntilFrame);
		if (GKitCameraDiagnostics::IsLifecycleLoggingEnabled())
		{
			UE_LOG(LogGKitCameraDirector, Log,
				TEXT("[Lifecycle][Frame=%llu] OperatorReconstructionPending Source=%s(%p) GraceUntilFrame=%llu"),
				static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Source), static_cast<const void*>(Source),
				static_cast<unsigned long long>(GraceUntilFrame));
		}
	};
	if (const TWeakObjectPtr<UGKitCameraOperatorComponent>* Cached = Operators.Find(Source))
	{
		if (UGKitCameraOperatorComponent* CachedOperator = Cached->Get())
		{
			if (CachedOperator->GetOwner() == Source)
			{
				if (CachedOperator->ResolveReferences())
				{
					OperatorReconstructionGraceFrames.Remove(Source);
					return CachedOperator;
				}
				if (CachedOperator->IsCameraReferenceRecoveryPending())
				{
					BeginReconstructionGrace();
					if (IsOperatorReconstructionPending(Source)) return CachedOperator;
				}
			}
		}
		else if (bHadCachedOperator && !OperatorReconstructionGraceFrames.Contains(Source))
		{
			BeginReconstructionGrace();
		}
		Operators.Remove(Source);
	}
	else if (bHadCachedOperator && !OperatorReconstructionGraceFrames.Contains(Source))
	{
		BeginReconstructionGrace();
	}

	TArray<UGKitCameraOperatorComponent*> Found;
	Source->GetComponents(Found);
	if (Found.Num() != 1)
	{
		if (Found.Num() > 1) UE_LOG(LogGKitCameraDirector, Error, TEXT("Camera source %s has multiple Operators."), *GetNameSafe(Source));
		if (Found.IsEmpty() && IsOperatorReconstructionPending(Source)) return nullptr;
		Operators.Remove(Source);
		OperatorReconstructionGraceFrames.Remove(Source);
		return nullptr;
	}
	if (!Found[0]->ResolveReferences())
	{
		if (Found[0]->IsCameraReferenceRecoveryPending() && !OperatorReconstructionGraceFrames.Contains(Source))
			BeginReconstructionGrace();
		if (IsOperatorReconstructionPending(Source) || Found[0]->IsCameraReferenceRecoveryPending())
		{
			Operators.Add(Source, Found[0]);
			return Found[0];
		}
		Operators.Remove(Source);
		OperatorReconstructionGraceFrames.Remove(Source);
		return nullptr;
	}
	OperatorReconstructionGraceFrames.Remove(Source);
	Operators.Add(Source, Found[0]);
	return Found[0];
}

bool AGKitCameraDirector::IsOperatorReconstructionPending(AActor* Source) const
{
	if (!IsValid(Source)) return false;
	const uint64* GraceUntilFrame = OperatorReconstructionGraceFrames.Find(Source);
	if (!GraceUntilFrame) return false;
	return GFrameCounter <= *GraceUntilFrame;
}

UGKitCameraSyncComponent* AGKitCameraDirector::FindSync(APawn* Pawn) const
{
	if (!IsValid(Pawn)) return nullptr;
	TArray<UGKitCameraSyncComponent*> Found;
	Pawn->GetComponents(Found);
	if (Found.Num() > 1)
	{
		UE_LOG(LogGKitCameraDirector, Error, TEXT("Pawn %s has ambiguous CameraSync components."), *GetNameSafe(Pawn));
		return nullptr;
	}
	return Found.IsEmpty() ? nullptr : Found[0];
}

FViewTargetTransitionParams AGKitCameraDirector::DefaultTransition() const
{
	FViewTargetTransitionParams Result;
	Result.BlendTime = FMath::Max(0.0f, DefaultBlendTime);
	Result.BlendFunction = DefaultBlendFunction;
	Result.BlendExp = DefaultBlendExponent;
	Result.bLockOutgoing = bDefaultLockOutgoing;
	return Result;
}

bool AGKitCameraDirector::ResolveCamera(AActor* Source, UCameraComponent* ExplicitCamera, UCameraComponent*& OutCamera)
{
	OutCamera = nullptr;
	if (!IsValid(Source) || Source->GetWorld() != GetWorld()) return false;
	if (ExplicitCamera)
	{
		if (!IsValid(ExplicitCamera) || ExplicitCamera->GetOwner() != Source) return false;
		OutCamera = ExplicitCamera;
		return true;
	}
	TArray<UGKitCameraOperatorComponent*> OperatorsFound;
	Source->GetComponents(OperatorsFound);
	if (OperatorsFound.Num() > 1)
	{
		UE_LOG(LogGKitCameraDirector, Error, TEXT("Camera source %s has multiple Operators; select one unambiguous rig."), *GetNameSafe(Source));
		return false;
	}
	if (OperatorsFound.Num() == 1)
	{
		UGKitCameraOperatorComponent* Operator = FindOperator(Source);
		OutCamera = Operator ? Operator->GetCamera() : nullptr;
		return IsValid(OutCamera);
	}
	if (APawn* Pawn = Cast<APawn>(Source))
	{
		TArray<UGKitPawnCameraSourceComponent*> Sources;
		Pawn->GetComponents(Sources);
		if (Sources.Num() > 1)
		{
			UE_LOG(LogGKitCameraDirector, Error, TEXT("Pawn %s has multiple PawnCameraSource declarations."), *GetNameSafe(Pawn));
			return false;
		}
		if (Sources.Num() == 1)
		{
			OutCamera = Sources[0]->GetCameraComponent();
			if (!IsValid(OutCamera) || OutCamera->GetOwner() != Source)
			{
				UE_LOG(LogGKitCameraDirector, Error,
					TEXT("Pawn camera declaration on %s must reference a Camera Component owned by that Pawn."), *GetNameSafe(Source));
				return false;
			}
			return true;
		}
	}
	if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredSources.Find(Source); Registered && Registered->IsValid())
	{
		OutCamera = Registered->Get();
		return OutCamera->GetOwner() == Source;
	}
	TArray<UCameraComponent*> Cameras;
	Source->GetComponents(Cameras);
	if (Cameras.Num() != 1)
	{
		if (Cameras.Num() > 1) UE_LOG(LogGKitCameraDirector, Error, TEXT("Camera source %s has multiple Camera Components; pass the exact component."), *GetNameSafe(Source));
		return false;
	}
	OutCamera = Cameras[0];
	return IsValid(OutCamera);
}

bool AGKitCameraDirector::RegisterCameraSource(AActor* Source, UCameraComponent* Camera)
{
	UCameraComponent* Resolved = nullptr;
	if (!ResolveCamera(Source, Camera, Resolved)) return false;
	RegisteredSources.Add(Source, Resolved);
	Source->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleSourceEndPlay);
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::UnregisterCameraSource(AActor* Source)
{
	if (!IsValid(Source) || IsRigInUse(Source)) return false;
	RegisteredSources.Remove(Source);
	Operators.Remove(Source);
	OperatorReconstructionGraceFrames.Remove(Source);
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::IsCameraSourceRegistered(AActor* Source) const
{
	return IsValid(Source) && RegisteredSources.Contains(Source);
}

AGKitCameraDirector::FRuntimeTarget AGKitCameraDirector::ToRuntimeTarget(const FGKitCameraTarget& Target)
{
	FRuntimeTarget Result;
	if (!Target.IsValidTarget()) return Result;
	Result.bSet = true;
	Result.Actor = Target.Actor;
	Result.Component = Target.Component;
	Result.Socket = Target.Socket;
	Result.bWorld = Target.bUseWorldTransform;
	Result.WorldTransform = Target.WorldTransform;
	if (Target.Component && !Result.Actor.IsValid()) Result.Actor = Target.Component->GetOwner();
	return Result;
}

AGKitCameraDirector::FRuntimeActivation AGKitCameraDirector::ToRuntimeActivation(const FGKitCameraActivation& Activation)
{
	FRuntimeActivation Result;
	Result.AnchorAction = Activation.AnchorAction;
	if (Activation.AnchorAction == EGKitCameraTargetAction::Set) Result.Anchor = ToRuntimeTarget(Activation.Anchor);
	Result.FocusAction = Activation.FocusAction;
	if (Activation.FocusAction == EGKitCameraTargetAction::Set) Result.Focus = ToRuntimeTarget(Activation.Focus);
	return Result;
}

FGKitCameraTarget AGKitCameraDirector::ToBlueprintTarget(const FRuntimeTarget& Target)
{
	FGKitCameraTarget Result;
	Result.Actor = Target.Actor.Get();
	Result.Component = Target.Component.Get();
	Result.Socket = Target.Socket;
	Result.bUseWorldTransform = Target.bWorld;
	Result.WorldTransform = Target.WorldTransform;
	return Result;
}

AGKitCameraDirector::FRuntimeCameraState AGKitCameraDirector::CaptureRuntimeState(const UGKitCameraOperatorComponent* Operator) const
{
	FRuntimeCameraState Result;
	if (!IsValid(Operator)) return Result;
	const FGKitCameraActivation Captured = Operator->CaptureActivation();
	if (Captured.AnchorAction == EGKitCameraTargetAction::Set) Result.Anchor = ToRuntimeTarget(Captured.Anchor);
	if (Captured.FocusAction == EGKitCameraTargetAction::Set) Result.Focus = ToRuntimeTarget(Captured.Focus);
	return Result;
}

bool AGKitCameraDirector::PrepareRuntimeState(UGKitCameraOperatorComponent* Operator,
	const FRuntimeCameraState& Base, const FRuntimeActivation& Activation, FRuntimeCameraState& OutState) const
{
	OutState = Base;
	if (!IsValid(Operator))
	{
		return Activation.AnchorAction == EGKitCameraTargetAction::Keep
			&& Activation.FocusAction == EGKitCameraTargetAction::Keep;
	}
	const auto ApplyAction = [this](const EGKitCameraTargetAction Action, const FRuntimeTarget& Target,
		FRuntimeTarget& OutTarget, UGKitCameraTrackingComponent* Track)
	{
		switch (Action)
		{
		case EGKitCameraTargetAction::Keep:
			return true;
		case EGKitCameraTargetAction::Clear:
			OutTarget = FRuntimeTarget();
			return true;
		case EGKitCameraTargetAction::Set:
			if (!IsValid(Track) || !Target.bSet) return false;
			if (Target.bWorld)
			{
				if (Target.WorldTransform.ContainsNaN()) return false;
			}
			else if (Target.Component.IsValid())
			{
				if (Target.Component->GetWorld() != GetWorld() || Target.Component->GetOwner() != Target.Actor.Get()) return false;
				if (!Target.Socket.IsNone() && !Target.Component->DoesSocketExist(Target.Socket)) return false;
			}
			else if (!Target.Actor.IsValid() || Target.Actor->GetWorld() != GetWorld() || !Target.Socket.IsNone()) return false;
			OutTarget = Target;
			return true;
		default:
			return false;
		}
	};
	if (!ApplyAction(Activation.AnchorAction, Activation.Anchor, OutState.Anchor, Operator->GetAnchor())) return false;
	if (!ApplyAction(Activation.FocusAction, Activation.Focus, OutState.Focus, Operator->GetAimTarget())) return false;
	return true;
}

bool AGKitCameraDirector::ApplyRuntimeState(UGKitCameraOperatorComponent* Operator,
	const FRuntimeCameraState& State, const bool bSnap)
{
	if (!IsValid(Operator)) return false;
	FGKitCameraActivation Activation;
	Activation.AnchorAction = State.Anchor.bSet ? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
	Activation.Anchor = ToBlueprintTarget(State.Anchor);
	Activation.FocusAction = State.Focus.bSet ? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
	Activation.Focus = ToBlueprintTarget(State.Focus);
	return Operator->ApplyActivation(Activation, bSnap);
}

bool AGKitCameraDirector::IsRigInUse(AActor* Actor) const
{
	if (!IsValid(Actor)) return false;
	if (Actor == ViewTarget.Target || Actor == PendingViewTarget.Target || Actor == ActiveSource.Get()
		|| Actor == LockedOutgoingSource.Get() || Actor == BaseCamera.Source.Get()) return true;
	const auto StateTargetsActor = [Actor](const FRuntimeCameraState& State)
	{
		return State.Anchor.Actor.Get() == Actor || State.Focus.Actor.Get() == Actor
			|| (State.Anchor.Component.IsValid() && State.Anchor.Component->GetOwner() == Actor)
			|| (State.Focus.Component.IsValid() && State.Focus.Component->GetOwner() == Actor);
	};
	const auto ActivationTargetsActor = [Actor](const FRuntimeActivation& Activation)
	{
		const auto TargetMatches = [Actor](const FRuntimeTarget& Target)
		{
			return Target.Actor.Get() == Actor
				|| (Target.Component.IsValid() && Target.Component->GetOwner() == Actor);
		};
		return (Activation.AnchorAction == EGKitCameraTargetAction::Set && TargetMatches(Activation.Anchor))
			|| (Activation.FocusAction == EGKitCameraTargetAction::Set && TargetMatches(Activation.Focus));
	};
	if (StateTargetsActor(BaseCamera.EffectiveState)) return true;
	for (const FGuid& Handle : RequestOrder)
	{
		if (const FCameraRequest* Request = Requests.Find(Handle); Request
			&& (Request->Source.Get() == Actor || StateTargetsActor(Request->EffectiveState)
				|| ActivationTargetsActor(Request->Activation))) return true;
	}
	return false;
}

FGuid AGKitCameraDirector::UseCamera(AActor* Source, UCameraComponent* Camera,
	const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition)
{
	if (!IsValid(Source) && IsValid(Camera)) Source = Camera->GetOwner();
	UCameraComponent* ResolvedCamera = nullptr;
	if (!ResolveCamera(Source, Camera, ResolvedCamera)) return FGuid();
	FCameraRequest Request;
	Request.Source = Source;
	Request.Camera = ResolvedCamera;
	Request.bUseCalcCamera = false;
	Request.Activation = ToRuntimeActivation(Activation);
	Request.Transition = Transition.IsSpecified() ? Transition.ToTransitionParams() : DefaultTransition();
	UGKitCameraOperatorComponent* Operator = FindOperator(Source);
	Request.bUseOperator = Operator && (!Camera || Operator->GetCamera() == ResolvedCamera);
	if (Request.bUseOperator)
	{
		if (!IsRigInUse(Source))
		{
			APawn* Pawn = LocalController() ? LocalController()->GetPawn() : nullptr;
			Operator->InitializeForPawn(Pawn, LocalController(), true);
		}
		FRuntimeCameraState Base = BaseCamera.Source.Get() == Source
			? BaseCamera.EffectiveState : CaptureRuntimeState(Operator);
		for (int32 Index = RequestOrder.Num() - 1; Index >= 0; --Index)
		{
			if (const FCameraRequest* Existing = Requests.Find(RequestOrder[Index]); Existing
				&& Existing->Source.Get() == Source && Existing->bUseOperator)
			{
				Base = Existing->EffectiveState;
				break;
			}
		}
		if (!PrepareRuntimeState(Operator, Base, Request.Activation, Request.EffectiveState)) return FGuid();
	}
	else if (Activation.AnchorAction != EGKitCameraTargetAction::Keep
		|| Activation.FocusAction != EGKitCameraTargetAction::Keep)
	{
		UE_LOG(LogGKitCameraDirector, Warning, TEXT("Camera source %s has no Operator for the requested activation."), *GetNameSafe(Source));
		return FGuid();
	}
	RegisteredSources.Add(Source, ResolvedCamera);
	return SubmitRequest(MoveTemp(Request));
}

FGuid AGKitCameraDirector::CreateCamera(TSubclassOf<AActor> RigClass,
	const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition)
{
	if (!RigClass) RigClass = DefaultCinematicRigClass;
	if (!RigClass || !GetWorld()) return FGuid();
	APawn* Pawn = LocalController() ? LocalController()->GetPawn() : nullptr;
	FTransform SpawnTransform = FTransform::Identity;
	if (IsValid(Pawn)) SpawnTransform.SetLocation(Pawn->GetActorLocation());
	FActorSpawnParameters Parameters;
	Parameters.Owner = LocalController();
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Rig = GetWorld()->SpawnActor<AActor>(RigClass, SpawnTransform, Parameters);
	if (!IsValid(Rig)) return FGuid();
	UGKitCameraOperatorComponent* Operator = FindOperator(Rig);
	UCameraComponent* Camera = Operator ? Operator->GetCamera() : nullptr;
	if (!Operator || !IsValid(Camera))
	{
		Rig->Destroy();
		UE_LOG(LogGKitCameraDirector, Warning, TEXT("Spawned rig class %s has no valid Camera Operator composition."), *GetNameSafe(RigClass));
		return FGuid();
	}
	OwnedRigs.Add(Rig);
	Operator->InitializeForPawn(Pawn, IsValid(Pawn) ? LocalController() : nullptr, true);
	FRuntimeCameraState Base = CaptureRuntimeState(Operator);
	if (Activation.AnchorAction == EGKitCameraTargetAction::Keep && !Base.Anchor.bSet
		&& IsValid(Pawn) && Operator->GetAnchor())
	{
		Base.Anchor.bSet = true;
		Base.Anchor.Actor = Pawn;
	}
	FRuntimeCameraState Effective;
	if (!PrepareRuntimeState(Operator, Base, ToRuntimeActivation(Activation), Effective))
	{
		OwnedRigs.Remove(Rig);
		Rig->Destroy();
		return FGuid();
	}
	FCameraRequest Request;
	Request.Source = Rig;
	Request.Camera = Camera;
	Request.bUseCalcCamera = false;
	Request.Activation = ToRuntimeActivation(Activation);
	Request.bUseOperator = true;
	Request.EffectiveState = Effective;
	Request.Transition = Transition.IsSpecified() ? Transition.ToTransitionParams() : DefaultTransition();
	return SubmitRequest(MoveTemp(Request));
}

FGuid AGKitCameraDirector::CreateCameraAtTransform(const FTransform WorldCameraTransform)
{
	if (!GetWorld() || WorldCameraTransform.ContainsNaN()) return FGuid();
	FActorSpawnParameters Parameters;
	Parameters.Owner = LocalController();
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACameraActor* CameraActor = GetWorld()->SpawnActor<ACameraActor>(
		ACameraActor::StaticClass(), WorldCameraTransform, Parameters);
	UCameraComponent* Camera = IsValid(CameraActor) ? CameraActor->GetCameraComponent() : nullptr;
	if (!IsValid(CameraActor) || !IsValid(Camera) || Camera->GetOwner() != CameraActor)
	{
		if (IsValid(CameraActor)) CameraActor->Destroy();
		return FGuid();
	}
	const FGuid Handle = FGuid::NewGuid();
	FCreatedCameraResource Resource;
	Resource.Source = CameraActor;
	Resource.Camera = Camera;
	CreatedCameraResources.Add(Handle, Resource);
	OwnedRigs.Add(CameraActor);
	RegisterCameraSource(CameraActor, Camera);
	return Handle;
}

FGuid AGKitCameraDirector::CreateCameraFromRig(const TSubclassOf<AActor> RigClass,
	const FTransform InitialTransform)
{
	const TSubclassOf<AActor> ResolvedRigClass = RigClass ? RigClass : DefaultCinematicRigClass;
	if (!ResolvedRigClass || !GetWorld() || InitialTransform.ContainsNaN())
	{
		if (!ResolvedRigClass)
			UE_LOG(LogGKitCameraDirector, Warning, TEXT("Create Camera From Rig requires an explicit Rig Class or the Director's Default Cinematic Rig Class."));
		return FGuid();
	}
	FActorSpawnParameters Parameters;
	Parameters.Owner = LocalController();
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Rig = GetWorld()->SpawnActor<AActor>(ResolvedRigClass, InitialTransform, Parameters);
	UGKitCameraOperatorComponent* Operator = IsValid(Rig) ? FindOperator(Rig) : nullptr;
	UCameraComponent* Camera = Operator ? Operator->GetCamera() : nullptr;
	if (!IsValid(Rig) || !IsValid(Operator) || !IsValid(Camera))
	{
		if (IsValid(Rig)) Rig->Destroy();
		UE_LOG(LogGKitCameraDirector, Warning,
			TEXT("Create Camera From Rig class %s requires an authored Actor with one valid Camera Operator and Camera Component."),
			*GetNameSafe(ResolvedRigClass));
		return FGuid();
	}
	Operator->SetOwningController(LocalController());
	const FGuid Handle = FGuid::NewGuid();
	FCreatedCameraResource Resource;
	Resource.Source = Rig;
	Resource.Camera = Camera;
	Resource.Operator = Operator;
	CreatedCameraResources.Add(Handle, Resource);
	OwnedRigs.Add(Rig);
	RegisterCameraSource(Rig, Camera);
	return Handle;
}

FGuid AGKitCameraDirector::CreateDefaultCinematicCamera(const FTransform InitialTransform)
{
	if (!DefaultCinematicRigClass)
	{
		UE_LOG(LogGKitCameraDirector, Warning, TEXT("Create Default Cinematic Camera requires Default Cinematic Rig Class on this Director."));
		return FGuid();
	}
	return CreateCameraFromRig(DefaultCinematicRigClass, InitialTransform);
}

bool AGKitCameraDirector::BlendToCamera(const FGuid CameraHandle, const FGKitCameraTransition& Transition)
{
	FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	AActor* Source = Resource ? Resource->Source.Get() : nullptr;
	UCameraComponent* Camera = Resource ? Resource->Camera.Get() : nullptr;
	if (!Resource || Resource->bReleaseRequested || !IsValid(Source) || !IsValid(Camera)
		|| Source->GetWorld() != GetWorld() || Camera->GetOwner() != Source) return false;

	const FViewTargetTransitionParams ResolvedTransition = Transition.IsSpecified()
		? Transition.ToTransitionParams() : DefaultTransition();
	if (Resource->RequestHandle.IsValid())
	{
		if (FCameraRequest* Existing = Requests.Find(Resource->RequestHandle))
		{
			if (ActiveHandle == Existing->Handle && RequestOrder.Last() == Existing->Handle) return true;
			RequestOrder.Remove(Existing->Handle);
			RequestOrder.Add(Existing->Handle);
			Existing->Transition = ResolvedTransition;
			ResolveView();
			return true;
		}
		Resource->RequestHandle.Invalidate();
	}

	FCameraRequest Request;
	Request.Source = Source;
	Request.Camera = Camera;
	Request.bUseOperator = Resource->Operator.IsValid();
	Request.bUseCalcCamera = false;
	Request.Transition = ResolvedTransition;
	if (UGKitCameraOperatorComponent* Operator = Resource->Operator.Get())
	{
		Operator->SetOwningController(LocalController());
		Request.EffectiveState = CaptureRuntimeState(Operator);
		Request.Activation = ToRuntimeActivation(Operator->CaptureActivation());
	}

	if (ActiveHandle.IsValid())
	{
		if (FCameraRequest* ActiveRequest = Requests.Find(ActiveHandle))
			if (UGKitCameraOperatorComponent* ActiveOperator = FindOperator(ActiveRequest->Source.Get()))
				ActiveRequest->OperatorState = ActiveOperator->CaptureRuntimeState();
	}
	else if (UGKitCameraOperatorComponent* ActiveOperator = FindOperator(ActiveSource.Get()))
	{
		BaseCamera.OperatorState = ActiveOperator->CaptureRuntimeState();
	}

	Request.Handle = FGuid::NewGuid();
	Resource->RequestHandle = Request.Handle;
	Requests.Add(Request.Handle, MoveTemp(Request));
	RequestOrder.Add(Resource->RequestHandle);
	RefreshObservedActors();
	ResolveView();
	return true;
}

bool AGKitCameraDirector::SetCameraAnchor(const FGuid CameraHandle,
	const FGKitCameraTarget& Target, const bool bSnap)
{
	FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	UGKitCameraOperatorComponent* Operator = Resource ? Resource->Operator.Get() : nullptr;
	if (!Resource || Resource->bReleaseRequested || !IsValid(Operator) || !Operator->GetAnchor()) return false;
	if (!Operator->SetAnchorTarget(Target, bSnap)) return false;
	const EGKitCameraTargetAction Action = Target.IsValidTarget()
		? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
	if (Resource->RequestHandle.IsValid())
		if (FCameraRequest* Request = Requests.Find(Resource->RequestHandle))
		{
			Request->EffectiveState = CaptureRuntimeState(Operator);
			Request->Activation.AnchorAction = Action;
			Request->Activation.Anchor = Action == EGKitCameraTargetAction::Set ? ToRuntimeTarget(Target) : FRuntimeTarget();
		}
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::SetCameraAimTarget(const FGuid CameraHandle,
	const FGKitCameraTarget& Target, const bool bSnap)
{
	FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	if (!Resource || Resource->bReleaseRequested) return false;
	if (UGKitCameraOperatorComponent* Operator = Resource->Operator.Get())
	{
		if (!IsValid(Operator) || !Operator->GetAimTarget() || !Operator->SetAimTarget(Target, bSnap)) return false;
		const EGKitCameraTargetAction Action = Target.IsValidTarget()
			? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
		if (Resource->RequestHandle.IsValid())
			if (FCameraRequest* Request = Requests.Find(Resource->RequestHandle))
			{
				Request->EffectiveState = CaptureRuntimeState(Operator);
				Request->Activation.FocusAction = Action;
				Request->Activation.Focus = Action == EGKitCameraTargetAction::Set ? ToRuntimeTarget(Target) : FRuntimeTarget();
			}
		RefreshObservedActors();
		return true;
	}

	AActor* Source = Resource->Source.Get();
	if (!IsValid(Source) || !IsValid(Resource->Camera.Get()) || !Target.IsValidTarget()) return false;
	FVector TargetLocation = FVector::ZeroVector;
	if (Target.bUseWorldTransform)
	{
		TargetLocation = Target.WorldTransform.GetLocation();
	}
	else if (IsValid(Target.Component))
	{
		if (Target.Component->GetWorld() != GetWorld()
			|| (!Target.Socket.IsNone() && !Target.Component->DoesSocketExist(Target.Socket))) return false;
		TargetLocation = Target.Socket.IsNone()
			? Target.Component->GetComponentLocation()
			: Target.Component->GetSocketLocation(Target.Socket);
	}
	else if (IsValid(Target.Actor) && Target.Actor->GetWorld() == GetWorld() && Target.Socket.IsNone())
	{
		TargetLocation = Target.Actor->GetActorLocation();
	}
	else return false;
	UCameraComponent* Camera = Resource->Camera.Get();
	const FVector Direction = TargetLocation - Camera->GetComponentLocation();
	if (Direction.IsNearlyZero() || Direction.ContainsNaN()) return false;
	const FQuat DesiredCameraRotation = FRotationMatrix::MakeFromX(Direction.GetSafeNormal()).ToQuat();
	const FQuat DesiredActorRotation = (DesiredCameraRotation * Camera->GetRelativeRotation().Quaternion().Inverse()).GetNormalized();
	return Source->SetActorRotation(DesiredActorRotation.Rotator());
}

bool AGKitCameraDirector::SetCameraScreenPosition(const FGuid CameraHandle, const FVector2D NormalizedUV)
{
	const FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	UGKitCameraOperatorComponent* Operator = Resource ? Resource->Operator.Get() : nullptr;
	UGKitCameraConstraintsComposerComponent* Composer = Operator ? Operator->GetConstraintsComposer() : nullptr;
	return IsValid(Composer) && Composer->SetScreenPosition(NormalizedUV);
}

AActor* AGKitCameraDirector::GetCreatedCameraSource(const FGuid CameraHandle) const
{
	const FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	return Resource ? Resource->Source.Get() : nullptr;
}

UCameraComponent* AGKitCameraDirector::GetCreatedCameraComponent(const FGuid CameraHandle) const
{
	const FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	return Resource ? Resource->Camera.Get() : nullptr;
}

UGKitCameraOperatorComponent* AGKitCameraDirector::GetCreatedCameraOperator(const FGuid CameraHandle) const
{
	const FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	return Resource ? Resource->Operator.Get() : nullptr;
}

bool AGKitCameraDirector::SetSimpleCameraWorldTransform(const FGuid CameraHandle, const FTransform WorldTransform)
{
	FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle);
	AActor* Source = Resource ? Resource->Source.Get() : nullptr;
	if (!Resource || Resource->bReleaseRequested || Resource->Operator.IsValid()
		|| !IsValid(Source) || WorldTransform.ContainsNaN()) return false;
	return Source->SetActorTransform(WorldTransform, false, nullptr, ETeleportType::TeleportPhysics);
}

FGuid AGKitCameraDirector::RequestPawnView(APawn* Pawn, const FGKitCameraActivation& Activation,
	const FGKitCameraTransition& Transition)
{
	const bool bCurrentPawn = !IsValid(Pawn);
	if (bCurrentPawn) Pawn = LocalController() ? LocalController()->GetPawn() : nullptr;
	if (!IsValid(Pawn) || Pawn->GetWorld() != GetWorld()) return FGuid();
	UCameraComponent* Camera = nullptr;
	AActor* Source = Pawn;
	bool bSpawnedRig = false;
	if (!ResolveCamera(Pawn, nullptr, Camera))
	{
		if (IsOperatorReconstructionPending(Pawn)
			|| (FindOperator(Pawn) && FindOperator(Pawn)->IsCameraReferenceRecoveryPending())
			|| (BaseCamera.ExplicitPawn.Get() == Pawn && BaseCamera.Source.IsValid()
				&& FindOperator(BaseCamera.Source.Get())
				&& FindOperator(BaseCamera.Source.Get())->IsCameraReferenceRecoveryPending()))
		{
			return FGuid();
		}
		if (BaseCamera.ExplicitPawn.Get() == Pawn && BaseCamera.bUseOperator
			&& BaseCamera.Source.IsValid() && BaseCamera.Camera.IsValid())
		{
			// The Pawn's already-resolved base rig is safe to use as this request's source.
			Source = BaseCamera.Source.Get();
			Camera = BaseCamera.Camera.Get();
		}
		else if (!DefaultRigClass)
		{
			Source = Pawn;
			Camera = nullptr;
		}
		else
		{
			FActorSpawnParameters Parameters;
			Parameters.Owner = LocalController();
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Source = GetWorld()->SpawnActor<AActor>(DefaultRigClass, Pawn->GetActorLocation(), FRotator::ZeroRotator, Parameters);
			if (!IsValid(Source)) return FGuid();
			UGKitCameraOperatorComponent* Operator = FindOperator(Source);
			Camera = Operator ? Operator->GetCamera() : nullptr;
			if (!Operator || !IsValid(Camera)) { Source->Destroy(); return FGuid(); }
			OwnedRigs.Add(Source);
			LogFallbackRigSpawn(TEXT("RequestPawnView"), TEXT("Pawn has no usable camera source after recovery checks"),
				Pawn, BaseCamera.Source.Get(), Source, Operator, Camera);
			Operator->InitializeForPawn(Pawn, Cast<APlayerController>(Pawn->GetController()), true);
			if (UGKitCameraTrackingComponent* Anchor = Operator->GetAnchor()) Anchor->SetTargetActor(Pawn, true);
			bSpawnedRig = true;
		}
	}
	else if (UGKitCameraOperatorComponent* PawnOperator = FindOperator(Source); PawnOperator && !IsRigInUse(Source))
	{
		APlayerController* PawnController = Cast<APlayerController>(Pawn->GetController());
		PawnOperator->InitializeForPawn(Pawn, PawnController, true);
		if (UGKitCameraTrackingComponent* Anchor = PawnOperator->GetAnchor(); Anchor && !Anchor->HasValidTrackingSource())
		{
			Anchor->SetTargetActor(Pawn, true);
		}
	}
	FCameraRequest Request;
	Request.Source = Source;
	Request.Camera = Camera;
	Request.bUseCalcCamera = !IsValid(Camera) && Cast<APawn>(Source) != nullptr;
	Request.Activation = ToRuntimeActivation(Activation);
	Request.ExplicitPawn = Pawn;
	Request.bCurrentPawn = bCurrentPawn;
	Request.bUseOperator = IsValid(FindOperator(Source));
	Request.Transition = Transition.IsSpecified() ? Transition.ToTransitionParams() : DefaultTransition();
	if (Request.bUseOperator)
	{
		UGKitCameraOperatorComponent* Operator = FindOperator(Source);
		FRuntimeCameraState Base = BaseCamera.Source.Get() == Source
			? BaseCamera.EffectiveState : CaptureRuntimeState(Operator);
		if (Activation.AnchorAction == EGKitCameraTargetAction::Keep && Operator->GetAnchor() && !Base.Anchor.bSet)
		{
			Base.Anchor.bSet = true;
			Base.Anchor.Actor = Pawn;
		}
		if (!PrepareRuntimeState(Operator, Base, Request.Activation, Request.EffectiveState))
		{
			if (bSpawnedRig && IsValid(Source))
			{
				OwnedRigs.Remove(Source);
				Source->Destroy();
			}
			return FGuid();
		}
	}
	else if (Request.Activation.AnchorAction != EGKitCameraTargetAction::Keep
		|| Request.Activation.FocusAction != EGKitCameraTargetAction::Keep) return FGuid();
	RegisteredSources.Add(Source, Camera);
	return SubmitRequest(MoveTemp(Request));
}

FGuid AGKitCameraDirector::RequestTemporaryViewToTarget(UObject* Target,
	const FGKitCameraTransition& Transition)
{
	FGKitCameraTarget CameraTarget;
	if (!GKitCameraUtils::MakeTargetFromObject(Target, CameraTarget)) return FGuid();
	FGKitCameraActivation Activation;
	Activation.AnchorAction = EGKitCameraTargetAction::Set;
	Activation.Anchor = CameraTarget;
	if (UGKitCameraOperatorComponent* Operator = GetActiveOperator(); Operator && Operator->GetAnchor())
	{
		return UseCamera(ActiveSource.Get(), ActiveCamera.Get(), Activation, Transition);
	}
	return CreateCamera(DefaultCinematicRigClass, Activation, Transition);
}

FGuid AGKitCameraDirector::RequestTemporaryViewToTransform(const FTransform WorldTransform,
	const FGKitCameraTransition& Transition)
{
	if (WorldTransform.ContainsNaN()) return FGuid();
	FGKitCameraTarget CameraTarget;
	CameraTarget.bUseWorldTransform = true;
	CameraTarget.WorldTransform = WorldTransform;
	FGKitCameraActivation Activation;
	Activation.AnchorAction = EGKitCameraTargetAction::Set;
	Activation.Anchor = CameraTarget;
	if (UGKitCameraOperatorComponent* Operator = GetActiveOperator(); Operator && Operator->GetAnchor())
	{
		return UseCamera(ActiveSource.Get(), ActiveCamera.Get(), Activation, Transition);
	}
	return CreateCamera(DefaultCinematicRigClass, Activation, Transition);
}

FGuid AGKitCameraDirector::SubmitRequest(FCameraRequest Request)
{
	if (!Request.Source.IsValid()
		|| (Request.Camera.IsValid() ? Request.Camera->GetOwner() != Request.Source.Get() : !Request.bUseCalcCamera)) return FGuid();
	if (ActiveHandle.IsValid())
	{
		if (FCameraRequest* ActiveRequest = Requests.Find(ActiveHandle))
			if (UGKitCameraOperatorComponent* Operator = FindOperator(ActiveRequest->Source.Get()))
				ActiveRequest->OperatorState = Operator->CaptureRuntimeState();
	}
	else if (UGKitCameraOperatorComponent* Operator = FindOperator(ActiveSource.Get()))
		BaseCamera.OperatorState = Operator->CaptureRuntimeState();
	Request.Handle = FGuid::NewGuid();
	const FGuid Handle = Request.Handle;
	Requests.Add(Handle, MoveTemp(Request));
	RequestOrder.Add(Handle);
	RefreshObservedActors();
	ResolveView();
	return Requests.Contains(Handle) ? Handle : FGuid();
}

bool AGKitCameraDirector::ReleaseCamera(const FGuid Handle, const FGKitCameraTransition& Transition, const EGKitCameraReturnMode ReturnMode)
{
	if (FCreatedCameraResource* Resource = CreatedCameraResources.Find(Handle))
	{
		if (Resource->bReleaseRequested) return false;
		Resource->bReleaseRequested = true;
		const FGuid RequestHandle = Resource->RequestHandle;
		const TWeakObjectPtr<UGKitMoveCameraAsyncAction> Move = ActiveCameraMoves.FindRef(Handle);
		if (UGKitMoveCameraAsyncAction* Action = Move.Get()) Action->Cancel();

		if (RequestHandle.IsValid()
			&& FinalizeCameraRequest(RequestHandle, EGKitCameraShotEndReason::Stopped, &Transition, ReturnMode, true))
		{
			return true;
		}
		PruneOwnedRigs();
		return true;
	}
	return FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Stopped, &Transition, ReturnMode, true);
}

bool AGKitCameraDirector::SetCameraRequestOwner(const FGuid Handle, AActor* LifecycleOwnerActor)
{
	FCameraRequest* Request = Requests.Find(Handle);
	if (!Request || !IsValid(LifecycleOwnerActor) || LifecycleOwnerActor->GetWorld() != GetWorld()) return false;
	Request->LifecycleOwner = LifecycleOwnerActor;
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::FinalizeCameraRequest(
	const FGuid Handle,
	const EGKitCameraShotEndReason Reason,
	const FGKitCameraTransition* TransitionOverride,
	const EGKitCameraReturnMode ReturnMode,
	const bool bResolveViewAfter)
{
	if (!Handle.IsValid()) return false;
	const bool bWasDeferringShotEvents = bDeferringShotEndEvents;
	bDeferringShotEndEvents = true;
	FCameraShotState ShotState;
	const bool bWasShot = CameraShots.RemoveAndCopyValue(Handle, ShotState);
	const int32 RequestIndex = RequestOrder.Find(Handle);
	const bool bHadRequest = Requests.Remove(Handle) > 0;
	const bool bWasTop = RequestIndex != INDEX_NONE && RequestIndex == RequestOrder.Num() - 1;
	if (RequestIndex != INDEX_NONE) RequestOrder.RemoveAt(RequestIndex);
	if (!bWasShot && !bHadRequest && RequestIndex == INDEX_NONE)
	{
		bDeferringShotEndEvents = bWasDeferringShotEvents;
		return false;
	}

	if (bWasTop && !bEnding && !IsExternalCameraControlActive())
	{
		PendingReturnMode = bWasShot && !TransitionOverride ? ShotState.ReturnMode : ReturnMode;
		bReturningToPreviousRequest = true;
		FViewTargetTransitionParams ResolvedTransition = DefaultTransition();
		if (TransitionOverride && TransitionOverride->IsSpecified())
		{
			ResolvedTransition = TransitionOverride->ToTransitionParams();
		}
		else if (bWasShot && ShotState.ExitTransition.IsSpecified())
		{
			ResolvedTransition = ShotState.ExitTransition.ToTransitionParams();
		}
		if (bResolveViewAfter)
		{
			ResolveView(&ResolvedTransition);
			if (!bResolvingView) bReturningToPreviousRequest = false;
		}
		else
		{
			DeferredViewTransition = ResolvedTransition;
			bHasDeferredViewTransition = true;
			if (bResolvingView) bResolveViewAgain = true;
		}
	}

	if (!bEnding)
	{
		RefreshObservedActors();
		PruneOwnedRigs();
	}
	if (bWasShot)
	{
		PendingCameraShotEndEvents.Emplace(Handle, Reason);
	}
	bDeferringShotEndEvents = bWasDeferringShotEvents;
	FlushCameraShotEndEvents();
	return true;
}

bool AGKitCameraDirector::IsCameraRequestRegistered(const FGuid Handle) const
{
	FGuid RequestHandle = Handle;
	if (const FCreatedCameraResource* Resource = CreatedCameraResources.Find(Handle))
	{
		if (!Resource->RequestHandle.IsValid()) return false;
		RequestHandle = Resource->RequestHandle;
	}
	const FCameraRequest* Request = Requests.Find(RequestHandle);
	if (!Request || !RequestOrder.Contains(RequestHandle)) return false;
	if (Request->bCurrentPawn && !IsValid(LocalController() ? LocalController()->GetPawn() : nullptr)) return true;
	return Request->Source.IsValid()
		&& (Request->Camera.IsValid() ? Request->Camera->GetOwner() == Request->Source.Get() : Request->bUseCalcCamera);
}

bool AGKitCameraDirector::IsCameraTransitionComplete(const FGuid Handle) const
{
	FGuid RequestHandle = Handle;
	if (const FCreatedCameraResource* Resource = CreatedCameraResources.Find(Handle))
	{
		if (!Resource->RequestHandle.IsValid()) return false;
		RequestHandle = Resource->RequestHandle;
	}
	return bHasPOV && RequestHandle.IsValid() && ActiveHandle == RequestHandle && !bTransitionPending
		&& !PendingViewTarget.Target && BlendTimeToGo <= 0.0f && !IsExternalCameraControlActive();
}

void AGKitCameraDirector::RegisterCameraMove(const FGuid CameraHandle, UGKitMoveCameraAsyncAction* MoveAction)
{
	if (!CameraHandle.IsValid() || !IsValid(MoveAction)) return;
	const TWeakObjectPtr<UGKitMoveCameraAsyncAction> Existing = ActiveCameraMoves.FindRef(CameraHandle);
	if (Existing.IsValid() && Existing.Get() != MoveAction)
		Existing->Cancel();
	ActiveCameraMoves.Add(CameraHandle, MoveAction);
}

void AGKitCameraDirector::UnregisterCameraMove(const FGuid CameraHandle, UGKitMoveCameraAsyncAction* MoveAction)
{
	if (TWeakObjectPtr<UGKitMoveCameraAsyncAction>* Existing = ActiveCameraMoves.Find(CameraHandle))
		if (Existing->Get() == MoveAction) ActiveCameraMoves.Remove(CameraHandle);
}

bool AGKitCameraDirector::ResolveBaseCamera(FCameraRequest& OutBase)
{
	APawn* PreviousBasePawn = BasePawn.Get();
	const FCameraRequest PreviousBase = BaseCamera;
	APlayerController* Controller = LocalController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!IsValid(Pawn)) Pawn = nullptr;
	if (BasePawn.Get() == Pawn && BaseCamera.Source.IsValid()
		&& (BaseCamera.Camera.IsValid() || BaseCamera.bUseCalcCamera))
	{
		OutBase = BaseCamera;
		return true;
	}
	BasePawn = Pawn;
	BaseCamera = FCameraRequest();
	if (!IsValid(Pawn))
	{
		BaseCamera.Source = Controller;
		BaseCamera.bUseOperator = false;
		BaseCamera.bUseCalcCamera = true;
		BaseCamera.Transition = DefaultTransition();
		OutBase = BaseCamera;
		return IsValid(Controller);
	}

	UCameraComponent* Camera = nullptr;
	AActor* Source = Pawn;
	if (!ResolveCamera(Pawn, nullptr, Camera))
	{
		AActor* PreviousSource = PreviousBase.Source.Get();
		const bool bPreviousBaseIsGameplayFallback = PreviousBasePawn == Pawn
			&& PreviousBase.ExplicitPawn.Get() == Pawn && IsValid(PreviousSource)
			&& PreviousSource != Pawn && OwnedRigs.Contains(PreviousSource);
		UGKitCameraOperatorComponent* PreviousFallbackOperator = bPreviousBaseIsGameplayFallback
			? FindOperator(PreviousSource) : nullptr;
		if (bPreviousBaseIsGameplayFallback)
		{
			UCameraComponent* PreviousFallbackCamera = nullptr;
			if (ResolveCamera(PreviousSource, nullptr, PreviousFallbackCamera))
			{
				BasePawn = Pawn;
				BaseCamera = PreviousBase;
				BaseCamera.Camera = PreviousFallbackCamera;
				OutBase = BaseCamera;
				return true;
			}
		}
		UGKitCameraOperatorComponent* ExistingOperator = FindOperator(Pawn);
		const bool bEngineReconstructionInProgress = GIsReconstructingBlueprintInstances
			|| Pawn->IsRunningUserConstructionScript()
			|| (bPreviousBaseIsGameplayFallback && PreviousSource->IsRunningUserConstructionScript());
		const bool bPreviousFallbackRecoveryPending = bPreviousBaseIsGameplayFallback
			&& (IsOperatorReconstructionPending(PreviousSource)
				|| (PreviousFallbackOperator && PreviousFallbackOperator->IsCameraReferenceRecoveryPending()));
		if (bEngineReconstructionInProgress || IsOperatorReconstructionPending(Pawn)
			|| (ExistingOperator && ExistingOperator->IsCameraReferenceRecoveryPending())
			|| bPreviousFallbackRecoveryPending)
		{
			// Keep the last logical base request while UE replaces Blueprint-created
			// components. ResolveCamera retries against the same Actor on the next update.
			if (PreviousBasePawn == Pawn && PreviousBase.Source.IsValid())
			{
				BasePawn = PreviousBasePawn;
				BaseCamera = PreviousBase;
			}
			OutBase = BaseCamera;
			return false;
		}
		if (DefaultRigClass)
		{
			FActorSpawnParameters Parameters;
			Parameters.Owner = Controller;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Rig = GetWorld()->SpawnActor<AActor>(DefaultRigClass, Pawn->GetActorLocation(), FRotator::ZeroRotator, Parameters);
			if (IsValid(Rig))
			{
				if (UGKitCameraOperatorComponent* Operator = FindOperator(Rig); Operator && Operator->GetCamera())
				{
					Source = Rig;
					Camera = Operator->GetCamera();
					OwnedRigs.Add(Rig);
					LogFallbackRigSpawn(TEXT("ResolveBaseCamera"), TEXT("Pawn has no usable camera source after recovery checks"),
						Pawn, PreviousSource, Rig, Operator, Camera);
					Operator->InitializeForPawn(Pawn, Controller, true);
					if (Operator->GetAnchor()) Operator->GetAnchor()->SetTargetActor(Pawn, true);
				}
				else Rig->Destroy();
			}
		}
	}
	BaseCamera.Source = Source;
	BaseCamera.Camera = Camera;
	BaseCamera.bUseCalcCamera = !IsValid(Camera) && Cast<APawn>(Source) != nullptr;
	BaseCamera.ExplicitPawn = Pawn;
	BaseCamera.Transition = DefaultTransition();
	if (UGKitCameraOperatorComponent* Operator = FindOperator(Source))
	{
		if (Source == Pawn)
		{
			Operator->InitializeForPawn(Pawn, Controller, true);
			if (UGKitCameraTrackingComponent* Anchor = Operator->GetAnchor(); Anchor && !Anchor->HasValidTrackingSource())
			{
				Anchor->SetTargetActor(Pawn, true);
			}
		}
		BaseCamera.bUseOperator = true;
		BaseCamera.EffectiveState = CaptureRuntimeState(Operator);
		if (!BaseCamera.EffectiveState.Anchor.bSet && Operator->GetAnchor())
		{
			BaseCamera.EffectiveState.Anchor.bSet = true;
			BaseCamera.EffectiveState.Anchor.Actor = Pawn;
		}
	}
	else BaseCamera.bUseOperator = false;
	if (IsValid(Source) && IsValid(Camera)) RegisteredSources.Add(Source, Camera);
	OutBase = BaseCamera;
	return IsValid(Source);
}

bool AGKitCameraDirector::TryRestoreBaseCameraFromGameplayFallback()
{
	if (IsExternalCameraControlActive()) return false;
	APawn* Pawn = LocalController() ? LocalController()->GetPawn() : nullptr;
	AActor* FallbackSource = BaseCamera.Source.Get();
	const bool bBaseUsesGameplayFallback = IsValid(Pawn) && BasePawn.Get() == Pawn
		&& BaseCamera.ExplicitPawn.Get() == Pawn && IsValid(FallbackSource)
		&& FallbackSource != Pawn && OwnedRigs.Contains(FallbackSource);
	const bool bBaseMayNeedOperatorRecovery = IsValid(Pawn) && BasePawn.Get() == Pawn
		&& BaseCamera.Source.Get() == Pawn && !BaseCamera.bUseOperator;
	bool bRequestUsesGameplayFallback = false;
	bool bRequestMayNeedOperatorRecovery = false;
	if (IsValid(Pawn))
	{
		for (const TPair<FGuid, FCameraRequest>& Pair : Requests)
		{
			const FCameraRequest& Request = Pair.Value;
			AActor* RequestSource = Request.Source.Get();
			if (Request.ExplicitPawn.Get() != Pawn) continue;
			if (IsValid(RequestSource) && RequestSource != Pawn && OwnedRigs.Contains(RequestSource))
			{
				bRequestUsesGameplayFallback = true;
			}
			else if (RequestSource == Pawn && !Request.bUseOperator)
				bRequestMayNeedOperatorRecovery = true;
		}
	}
	bool bHasPawnOperatorComponent = false;
	if (bBaseMayNeedOperatorRecovery || bRequestMayNeedOperatorRecovery)
	{
		TArray<UGKitCameraOperatorComponent*> PawnOperators;
		Pawn->GetComponents(PawnOperators);
		bHasPawnOperatorComponent = PawnOperators.Num() == 1;
	}
	const bool bBaseUsesUnoperatedPawnCamera = bBaseMayNeedOperatorRecovery && bHasPawnOperatorComponent;
	const bool bRequestUsesUnoperatedPawnCamera = bRequestMayNeedOperatorRecovery && bHasPawnOperatorComponent;
	const bool bUsesGameplayFallback = bBaseUsesGameplayFallback || bRequestUsesGameplayFallback;
	const bool bNeedsOperatorRecovery = bBaseUsesUnoperatedPawnCamera || bRequestUsesUnoperatedPawnCamera;
	if (!bUsesGameplayFallback && !bNeedsOperatorRecovery)
	{
		return false;
	}

	UCameraComponent* RecoveredCamera = nullptr;
	if (!ResolveCamera(Pawn, nullptr, RecoveredCamera) || !IsValid(RecoveredCamera)) return false;
	UGKitCameraOperatorComponent* RecoveredOperator = FindOperator(Pawn);
	if (bNeedsOperatorRecovery && !IsValid(RecoveredOperator)) return false;
	AActor* RecoveredFallbackSource = FallbackSource;
	if (bNeedsOperatorRecovery)
	{
		RecoveredOperator->SetOwningController(LocalController());
		RecoveredOperator->InitializeForPawn(Pawn, LocalController(), true);
		if (UGKitCameraTrackingComponent* Anchor = RecoveredOperator->GetAnchor();
			Anchor && !Anchor->HasValidTrackingSource())
		{
			Anchor->SetTargetActor(Pawn, true);
		}
	}

	bool bRecoveredFallbackRequest = false;
	bool bRecoveredPawnRequest = false;
	for (TPair<FGuid, FCameraRequest>& Pair : Requests)
	{
		FCameraRequest& Request = Pair.Value;
		AActor* RequestSource = Request.Source.Get();
		if (Request.ExplicitPawn.Get() != Pawn) continue;
		const bool bRequestIsGameplayFallback = IsValid(RequestSource)
			&& RequestSource != Pawn && OwnedRigs.Contains(RequestSource);
		if (bRequestIsGameplayFallback) RecoveredFallbackSource = RequestSource;
		const bool bRequestIsUnoperatedPawnCamera = RequestSource == Pawn && !Request.bUseOperator
			&& IsValid(RecoveredOperator);
		if (!bRequestIsGameplayFallback && !bRequestIsUnoperatedPawnCamera)
		{
			continue;
		}
		FRuntimeCameraState BaseState = RecoveredOperator
			? CaptureRuntimeState(RecoveredOperator) : FRuntimeCameraState();
		if (RecoveredOperator && !BaseState.Anchor.bSet && RecoveredOperator->GetAnchor())
		{
			BaseState.Anchor.bSet = true;
			BaseState.Anchor.Actor = Pawn;
		}
		FRuntimeCameraState EffectiveState;
		if (!PrepareRuntimeState(RecoveredOperator, BaseState, Request.Activation, EffectiveState)) continue;
		Request.Source = Pawn;
		Request.Camera = RecoveredCamera;
		Request.bUseCalcCamera = false;
		Request.bUseOperator = IsValid(RecoveredOperator);
		Request.EffectiveState = EffectiveState;
		Request.OperatorState = RecoveredOperator
			? RecoveredOperator->CaptureRuntimeState() : FGKitCameraOperatorRuntimeState();
		bRecoveredFallbackRequest |= bRequestIsGameplayFallback;
		bRecoveredPawnRequest |= bRequestIsUnoperatedPawnCamera;
	}

	const bool bRecoveredFallbackBase = bBaseUsesGameplayFallback;
	const bool bRecoveredPawnBase = bBaseUsesUnoperatedPawnCamera && IsValid(RecoveredOperator);
	const bool bDidRecover = bRecoveredFallbackBase || bRecoveredFallbackRequest
		|| bRecoveredPawnBase || bRecoveredPawnRequest;
	if (!bDidRecover) return false;
	if (bRecoveredFallbackBase || bRecoveredPawnBase)
	{
		BaseCamera.Source = Pawn;
		BaseCamera.Camera = RecoveredCamera;
		BaseCamera.bUseCalcCamera = false;
		BaseCamera.ExplicitPawn = Pawn;
		BaseCamera.Transition = DefaultTransition();
		BaseCamera.bUseOperator = IsValid(RecoveredOperator);
		BaseCamera.EffectiveState = RecoveredOperator
			? CaptureRuntimeState(RecoveredOperator) : FRuntimeCameraState();
		BaseCamera.OperatorState = RecoveredOperator
			? RecoveredOperator->CaptureRuntimeState() : FGKitCameraOperatorRuntimeState();
		if (RecoveredOperator && !BaseCamera.EffectiveState.Anchor.bSet && RecoveredOperator->GetAnchor())
		{
			BaseCamera.EffectiveState.Anchor.bSet = true;
			BaseCamera.EffectiveState.Anchor.Actor = Pawn;
		}
		BasePawn = Pawn;
	}

	if (GKitCameraDiagnostics::IsLifecycleLoggingEnabled())
	{
		if (bRecoveredFallbackBase || bRecoveredFallbackRequest)
		{
			UE_LOG(LogGKitCameraDirector, Log,
				TEXT("[Lifecycle][Frame=%llu] GameplayFallbackRecovered Pawn=%s(%p) Fallback=%s(%p) Camera=%s(%p)"),
				static_cast<unsigned long long>(GFrameCounter),
				*GetNameSafe(Pawn), static_cast<const void*>(Pawn),
				*GetNameSafe(RecoveredFallbackSource), static_cast<const void*>(RecoveredFallbackSource),
				*GetNameSafe(RecoveredCamera), static_cast<const void*>(RecoveredCamera));
		}
		if (bRecoveredPawnBase || bRecoveredPawnRequest)
		{
			UE_LOG(LogGKitCameraDirector, Log,
				TEXT("[Lifecycle][Frame=%llu] PawnOperatorRecovered Pawn=%s(%p) Operator=%s(%p) Camera=%s(%p)"),
				static_cast<unsigned long long>(GFrameCounter),
				*GetNameSafe(Pawn), static_cast<const void*>(Pawn),
				*GetNameSafe(RecoveredOperator), static_cast<const void*>(RecoveredOperator),
				*GetNameSafe(RecoveredCamera), static_cast<const void*>(RecoveredCamera));
		}
	}

	ResolveView();
	return true;
}

bool AGKitCameraDirector::ResolveTopCamera(FCameraRequest& OutRequest)
{
	// Sweep every request before selecting the top one so a hidden shot cannot retain its
	// policy after its source or camera has disappeared.
	for (int32 Index = RequestOrder.Num() - 1; Index >= 0; --Index)
	{
		const FGuid Handle = RequestOrder[Index];
		FCameraRequest* Request = Requests.Find(Handle);
		if (!Request)
		{
			FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
				EGKitCameraReturnMode::Resume, false);
			continue;
		}
		if (Request->bCurrentPawn)
		{
			APawn* CurrentPawn = LocalController() ? LocalController()->GetPawn() : nullptr;
			// RequestPawnView follows possession. Preserve its handle during a transient
			// unpossessed interval and let UpdatePossession rebind it to the next Pawn.
			if (!IsValid(CurrentPawn) || Request->ExplicitPawn.Get() != CurrentPawn) continue;
		}
		if (Request->Source.IsValid() && !Request->Camera.IsValid() && !Request->bUseCalcCamera)
		{
			UCameraComponent* ReboundCamera = nullptr;
			if (ResolveCamera(Request->Source.Get(), nullptr, ReboundCamera))
			{
				Request->Camera = ReboundCamera;
				Request->bUseOperator = IsValid(FindOperator(Request->Source.Get()));
			}
		}
		const bool bInvalidSource = !Request->Source.IsValid();
		const bool bInvalidCamera = Request->Camera.IsValid()
			? Request->Camera->GetOwner() != Request->Source.Get()
			: !Request->bUseCalcCamera;
		const UGKitCameraOperatorComponent* RecoveryOperator = !bInvalidSource && bInvalidCamera
			? FindOperator(Request->Source.Get()) : nullptr;
		const AActor* RequestSource = Request->Source.Get();
		const bool bEngineReconstructionInProgress = GIsReconstructingBlueprintInstances
			|| (IsValid(RequestSource) && RequestSource->IsRunningUserConstructionScript());
		if ((bInvalidSource || bInvalidCamera)
			&& !bEngineReconstructionInProgress
			&& !(RecoveryOperator && RecoveryOperator->IsCameraReferenceRecoveryPending())
			&& !(bInvalidCamera && IsOperatorReconstructionPending(Request->Source.Get())))
		{
			FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
				EGKitCameraReturnMode::Resume, false);
		}
	}
	for (int32 Index = RequestOrder.Num() - 1; Index >= 0; --Index)
	{
		FCameraRequest* Request = Requests.Find(RequestOrder[Index]);
		if (!Request) continue;
		if (Request && Request->bCurrentPawn)
		{
			APawn* CurrentPawn = LocalController() ? LocalController()->GetPawn() : nullptr;
			if (!IsValid(CurrentPawn) || Request->ExplicitPawn.Get() != CurrentPawn) continue;
		}
		if (!Request->Camera.IsValid() && !Request->bUseCalcCamera)
		{
			const AActor* RequestSource = Request->Source.Get();
			const UGKitCameraOperatorComponent* RecoveryOperator = Request->Source.IsValid()
				? FindOperator(Request->Source.Get()) : nullptr;
			if (GIsReconstructingBlueprintInstances
				|| (IsValid(RequestSource) && RequestSource->IsRunningUserConstructionScript())
				|| (RecoveryOperator && RecoveryOperator->IsCameraReferenceRecoveryPending())
				|| IsOperatorReconstructionPending(Request->Source.Get())) continue;
		}
		OutRequest = *Request;
		return true;
	}
	return ResolveBaseCamera(OutRequest);
}

bool AGKitCameraDirector::ApplyRequest(const FCameraRequest& Request)
{
	AActor* Source = Request.Source.Get();
	UCameraComponent* Camera = Request.Camera.Get();
	if (!IsValid(Source) || (!IsValid(Camera) && !Request.bUseCalcCamera)) return false;
	if (IsValid(Camera) && Camera->GetOwner() != Source) return false;
	const bool bSameSource = ActiveSource.Get() == Source;
	const bool bSameCamera = ActiveCamera.Get() == Camera;
	const APlayerController* Controller = LocalController();
	const bool bIsActualViewTarget = Controller ? Controller->GetViewTarget() == Source : GetViewTarget() == Source;
	const FMinimalViewInfo OutgoingPOV = GetCameraCacheView();
	bool bSameOperatorState = true;
	if (bSameSource && bSameCamera && Request.bUseOperator)
	{
		const FRuntimeCameraState* CurrentState = nullptr;
		if (ActiveHandle.IsValid())
		{
			if (const FCameraRequest* ActiveRequest = Requests.Find(ActiveHandle)) CurrentState = &ActiveRequest->EffectiveState;
		}
		else if (BaseCamera.Source.Get() == Source)
		{
			CurrentState = &BaseCamera.EffectiveState;
		}
		if (!CurrentState)
		{
			bSameOperatorState = false;
		}
		else
		{
			const auto TargetsEqual = [](const FRuntimeTarget& Left, const FRuntimeTarget& Right)
			{
				if (Left.bSet != Right.bSet || Left.bWorld != Right.bWorld) return false;
				if (!Left.bSet) return true;
				if (Left.bWorld) return Left.WorldTransform.Equals(Right.WorldTransform, 0.01f);
				return Left.Actor == Right.Actor && Left.Component == Right.Component && Left.Socket == Right.Socket;
			};
			bSameOperatorState = TargetsEqual(CurrentState->Anchor, Request.EffectiveState.Anchor)
				&& TargetsEqual(CurrentState->Focus, Request.EffectiveState.Focus);
			if (bReturningToPreviousRequest && Request.OperatorState.bValid) bSameOperatorState = false;
		}
	}
	if (Request.bUseOperator)
	{
		UGKitCameraOperatorComponent* Operator = FindOperator(Source);
		if (!IsValid(Operator)) return false;
		Operator->SetOwningController(LocalController());
		if (!(bSameSource && bSameCamera && bSameOperatorState))
		{
			if (!ApplyRuntimeState(Operator, Request.EffectiveState, true)) return false;
			if (bReturningToPreviousRequest)
			{
				if (PendingReturnMode == EGKitCameraReturnMode::Resume && Request.OperatorState.bValid)
					Operator->ResumeRuntimeState(Request.OperatorState);
				else
					Operator->ReinitializeForPawn(LocalController() ? LocalController()->GetPawn() : nullptr, LocalController());
			}
			else Operator->Evaluate(0.0f, true);
		}
	}
	if (IsExternalCameraControlActive()) return true;
	const bool bSameViewStateChanged = bSameSource && bSameCamera && !bSameOperatorState;
	if (bSameSource && bSameCamera && bIsActualViewTarget && !bSameViewStateChanged)
	{
		ActiveHandle = Request.Handle;
		UpdateCameraSync();
		return true;
	}
	if (bTransitionPending)
	{
		OnTransitionInterrupted.Broadcast(TransitionHandle, TransitionRevision);
		bTransitionPending = false;
		bHasLockedOutgoingPOV = false;
		LockedOutgoingSource.Reset();
	}
	const bool bSameActorDifferentCamera = bSameSource && !bSameCamera;
	const bool bNeedsLockedOutgoing = bSameActorDifferentCamera || bSameViewStateChanged;
	ActiveSource = Source;
	ActiveCamera = Camera;
	ActiveHandle = Request.Handle;
	if (Camera) RegisteredSources.Add(Source, Camera);
	const int64 Revision = ++TransitionRevision;
	TransitionHandle = Request.Handle;
	FViewTargetTransitionParams Transition = Request.Transition;
	if (!bHasPOV) Transition.BlendTime = 0.0f;
	bTransitionPending = Transition.BlendTime > 0.0f;
	SetViewTarget(Source, Transition);
	if (ViewTarget.Target == Source && !PendingViewTarget.Target) BlendTimeToGo = 0.0f;
	if (bNeedsLockedOutgoing && Transition.BlendTime > 0.0f)
	{
		ViewTarget.POV = OutgoingPOV;
		PendingViewTarget = ViewTarget;
		PendingViewTarget.Target = Source;
		BlendParams = Transition;
		BlendParams.bLockOutgoing = true;
		BlendTimeToGo = Transition.BlendTime;
		LockedOutgoingPOV = OutgoingPOV;
		LockedOutgoingSource = ViewTarget.Target;
		bHasLockedOutgoingPOV = true;
	}
	if (Transition.BlendTime > 0.0f) OnTransitionStarted.Broadcast(Request.Handle, Source, Revision);
	if (!bSameSource || !bSameCamera) OnActiveCameraSourceChanged.Broadcast(Source, Camera);
	UpdateCameraSync();
	return true;
}

void AGKitCameraDirector::ResolveView(const FViewTargetTransitionParams* TransitionOverride)
{
	if (bEnding || IsExternalCameraControlActive()) return;
	if (bResolvingView)
	{
		bResolveViewAgain = true;
		if (TransitionOverride)
		{
			DeferredViewTransition = *TransitionOverride;
			bHasDeferredViewTransition = true;
		}
		return;
	}
	// A null Possess callback is provisional. Do not expose a fallback camera while the
	// one-shot reconciliation decides whether the same Pawn is being possessed again.
	if (bPendingPossession && !IsValid(LocalController() ? LocalController()->GetPawn() : nullptr)) return;
	if (AActor* CurrentSource = ActiveSource.Get())
	{
		UGKitCameraOperatorComponent* CurrentOperator = FindOperator(CurrentSource);
		if (IsOperatorReconstructionPending(CurrentSource)
			|| (CurrentOperator && CurrentOperator->IsCameraReferenceRecoveryPending()))
		{
			// A Blueprint construction rerun can briefly unregister and recreate a referenced
			// Camera Component. Keep the current source/request during this bounded recovery window.
			return;
		}
	}
	bResolvingView = true;
	const FViewTargetTransitionParams* CurrentTransitionOverride = TransitionOverride;
	do
	{
		bResolveViewAgain = false;
		if (bEnding || IsExternalCameraControlActive()
			|| (bPendingPossession && !IsValid(LocalController() ? LocalController()->GetPawn() : nullptr)))
		{
			break;
		}
		FCameraRequest Desired;
		if (!ResolveTopCamera(Desired)) break;
		if (bHasDeferredViewTransition)
		{
			Desired.Transition = DeferredViewTransition;
			bHasDeferredViewTransition = false;
			CurrentTransitionOverride = nullptr;
		}
		else if (CurrentTransitionOverride)
		{
			Desired.Transition = *CurrentTransitionOverride;
			CurrentTransitionOverride = nullptr;
		}
		if (!ApplyRequest(Desired))
		{
			if (Desired.Handle.IsValid())
			{
				FinalizeCameraRequest(Desired.Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
					EGKitCameraReturnMode::Resume, false);
				bResolveViewAgain = true;
				continue;
			}
		}
	}
	while (bResolveViewAgain);
	RefreshObservedActors();
	PruneOwnedRigs();
	bResolvingView = false;
	bReturningToPreviousRequest = false;
	FlushCameraShotEndEvents();
	RefreshOperatorEvaluationOwnership();
}

UGKitCameraOperatorComponent* AGKitCameraDirector::GetActiveOperator() const
{
	if (IsExternalCameraControlActive()) return nullptr;
	AActor* ActiveCameraSource = ActiveSource.Get();
	if (!IsValid(ActiveCameraSource)
		|| (GetViewTarget() != ActiveCameraSource && PendingViewTarget.Target != ActiveCameraSource))
	{
		// During a Director blend the incoming source is PendingViewTarget and owns input.
		// Any other mismatch means an external system has taken the actual ViewTarget.
		return nullptr;
	}
	if (ActiveHandle.IsValid())
	{
		const FCameraRequest* ActiveRequest = Requests.Find(ActiveHandle);
		if (!ActiveRequest || !ActiveRequest->bUseOperator) return nullptr;
	}
	else if (!BaseCamera.bUseOperator)
	{
		return nullptr;
	}
	UGKitCameraOperatorComponent* Operator = FindOperator(ActiveCameraSource);
	return IsValid(Operator) && Operator->GetCamera() == ActiveCamera.Get() ? Operator : nullptr;
}

AActor* AGKitCameraDirector::GetActiveCameraSource() const
{
	return IsExternalCameraControlActive() ? GetViewTarget() : ActiveSource.Get();
}

UCameraComponent* AGKitCameraDirector::GetActiveCameraComponent() const
{
	if (!IsExternalCameraControlActive()) return ActiveCamera.Get();
	if (const TWeakObjectPtr<UCameraComponent>* Camera = RegisteredSources.Find(GetViewTarget())) return Camera->Get();
	return nullptr;
}

bool AGKitCameraDirector::GetFinalPlayerViewpoint(FVector& Location, FRotator& Rotation) const
{
	if (!bHasPOV) return false;
	const FMinimalViewInfo& POV = GetCameraCacheView();
	Location = POV.Location;
	Rotation = POV.Rotation;
	return !Location.ContainsNaN() && !Rotation.ContainsNaN();
}

bool AGKitCameraDirector::GetCameraLookRotation(FRotator& OutRotation) const
{
	OutRotation = FRotator::ZeroRotator;
	if (IsExternalCameraControlActive()) return false;
	if (const UGKitCameraOperatorComponent* Operator = GetActiveOperator())
	{
		OutRotation = Operator->GetLogicalLookRotation();
		return !OutRotation.ContainsNaN();
	}
	return false;
}

FRotator AGKitCameraDirector::GetCameraViewRotation() const
{
	return bHasPOV ? GetCameraCacheView().Rotation : FRotator::ZeroRotator;
}

bool AGKitCameraDirector::IsCameraReady() const
{
	return bHasPOV && IsValid(GetViewTarget());
}

bool AGKitCameraDirector::SetActiveCameraAnchor(const FGKitCameraTarget& Target, const bool bSnap)
{
	UGKitCameraOperatorComponent* Operator = GetActiveOperator();
	if (!IsValid(Operator)) return false;
	FGKitCameraActivation Activation;
	Activation.AnchorAction = Target.IsValidTarget() ? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
	Activation.Anchor = Target;
	FRuntimeCameraState Effective;
	const FRuntimeCameraState Base = ActiveHandle.IsValid() && Requests.Contains(ActiveHandle)
		? Requests.FindChecked(ActiveHandle).EffectiveState : BaseCamera.EffectiveState;
	if (!PrepareRuntimeState(Operator, Base, ToRuntimeActivation(Activation), Effective)) return false;
	if (!ApplyRuntimeState(Operator, Effective, bSnap)) return false;
	Operator->Evaluate(0.0f, bSnap);
	if (ActiveHandle.IsValid() && Requests.Contains(ActiveHandle))
	{
		FCameraRequest& Request = Requests.FindChecked(ActiveHandle);
		Request.EffectiveState = Effective;
		Request.Activation.AnchorAction = Activation.AnchorAction;
		Request.Activation.Anchor = ToRuntimeTarget(Activation.Anchor);
	}
	else BaseCamera.EffectiveState = Effective;
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::SetActiveCameraAimTarget(const FGKitCameraTarget& Target, const bool bSnap)
{
	UGKitCameraOperatorComponent* Operator = GetActiveOperator();
	if (!IsValid(Operator)) return false;
	FGKitCameraActivation Activation;
	Activation.FocusAction = Target.IsValidTarget() ? EGKitCameraTargetAction::Set : EGKitCameraTargetAction::Clear;
	Activation.Focus = Target;
	FRuntimeCameraState Effective;
	const FRuntimeCameraState Base = ActiveHandle.IsValid() && Requests.Contains(ActiveHandle)
		? Requests.FindChecked(ActiveHandle).EffectiveState : BaseCamera.EffectiveState;
	if (!PrepareRuntimeState(Operator, Base, ToRuntimeActivation(Activation), Effective)) return false;
	if (!ApplyRuntimeState(Operator, Effective, bSnap)) return false;
	Operator->Evaluate(0.0f, bSnap);
	if (ActiveHandle.IsValid() && Requests.Contains(ActiveHandle))
	{
		FCameraRequest& Request = Requests.FindChecked(ActiveHandle);
		Request.EffectiveState = Effective;
		Request.Activation.FocusAction = Activation.FocusAction;
		Request.Activation.Focus = ToRuntimeTarget(Activation.Focus);
	}
	else BaseCamera.EffectiveState = Effective;
	RefreshObservedActors();
	return true;
}

bool AGKitCameraDirector::SetActiveScreenPosition(const FVector2D NormalizedUV)
{
	UGKitCameraOperatorComponent* Operator = GetActiveOperator();
	UGKitCameraConstraintsComposerComponent* Composer = Operator ? Operator->GetConstraintsComposer() : nullptr;
	return IsValid(Composer) && Composer->SetScreenPosition(NormalizedUV);
}

int64 AGKitCameraDirector::BeginExternalCameraControl()
{
	if (ExternalTokens.IsEmpty())
	{
		if (ActiveHandle.IsValid())
		{
			if (FCameraRequest* ActiveRequest = Requests.Find(ActiveHandle))
				if (UGKitCameraOperatorComponent* Operator = FindOperator(ActiveRequest->Source.Get()))
					ActiveRequest->OperatorState = Operator->CaptureRuntimeState();
		}
		else if (UGKitCameraOperatorComponent* Operator = FindOperator(ActiveSource.Get()))
			BaseCamera.OperatorState = Operator->CaptureRuntimeState();
	}
	const int64 Token = ++NextExternalToken;
	ExternalTokens.Add(Token);
	RefreshOperatorEvaluationOwnership();
	if (bTransitionPending)
	{
		OnTransitionInterrupted.Broadcast(TransitionHandle, TransitionRevision);
		bTransitionPending = false;
		bHasLockedOutgoingPOV = false;
		LockedOutgoingSource.Reset();
	}
	UpdateCameraSync();
	return Token;
}

bool AGKitCameraDirector::EndExternalCameraControl(const int64 Token, const EGKitCameraReturnMode ReturnMode)
{
	return EndExternalCameraControlWithTransition(Token, ReturnMode, FGKitCameraTransition());
}

bool AGKitCameraDirector::EndExternalCameraControlWithTransition(const int64 Token,
	const EGKitCameraReturnMode ReturnMode, const FGKitCameraTransition& Transition)
{
	if (ExternalTokens.Remove(Token) == 0) return false;
	if (ExternalTokens.IsEmpty())
	{
		PendingReturnMode = ReturnMode;
		bReturningToPreviousRequest = true;
		const FViewTargetTransitionParams Override = Transition.IsSpecified()
			? Transition.ToTransitionParams() : DefaultTransition();
		ResolveView(&Override);
		bReturningToPreviousRequest = false;
	}
	RefreshOperatorEvaluationOwnership();
	return true;
}

void AGKitCameraDirector::UpdateCameraSync()
{
	UGKitCameraOperatorComponent* Operator = GetActiveOperator();
	const bool bActive = IsValid(Operator) && !IsExternalCameraControlActive();
	if (UGKitCameraSyncComponent* Sync = PossessedSync.Get())
		Sync->ApplyCameraState(bActive ? Operator->GetFinalCameraRotation() : FRotator::ZeroRotator,
			bActive, !bActive || !Operator->UsesControllerRotation());
}

void AGKitCameraDirector::RefreshOperatorEvaluationOwnership()
{
	TSet<TWeakObjectPtr<UGKitCameraOperatorComponent>> DesiredOperators;
	if (!bEnding && !IsExternalCameraControlActive())
	{
		AActor* SelectedSource = ActiveSource.Get();
		const bool bSelectedSourceIsDirectorTarget = IsValid(SelectedSource)
			&& (GetViewTarget() == SelectedSource || PendingViewTarget.Target == SelectedSource);
		if (bSelectedSourceIsDirectorTarget)
			if (UGKitCameraOperatorComponent* ActiveOperator = FindOperator(SelectedSource))
				DesiredOperators.Add(ActiveOperator);
		if (bTransitionPending && PendingViewTarget.Target == SelectedSource
			&& !BlendParams.bLockOutgoing && IsValid(ViewTarget.Target)
			&& ViewTarget.Target != ActiveSource.Get())
		{
			if (UGKitCameraOperatorComponent* OutgoingOperator = FindOperator(ViewTarget.Target))
				DesiredOperators.Add(OutgoingOperator);
		}
	}

	for (const TWeakObjectPtr<UGKitCameraOperatorComponent>& Existing : DirectorEvaluatedOperators)
	{
		if (!DesiredOperators.Contains(Existing))
		{
			if (UGKitCameraOperatorComponent* Operator = Existing.Get())
			{
				const bool bOwnerIsCurrentViewTarget = IsValid(Operator->GetOwner())
					&& Operator->GetOwner() == GetViewTarget();
				Operator->SetDirectorEvaluationEnabled(false, !bOwnerIsCurrentViewTarget);
			}
		}
	}
	for (const TWeakObjectPtr<UGKitCameraOperatorComponent>& Desired : DesiredOperators)
	{
		if (!DirectorEvaluatedOperators.Contains(Desired))
			if (UGKitCameraOperatorComponent* Operator = Desired.Get()) Operator->SetDirectorEvaluationEnabled(true);
	}
	DirectorEvaluatedOperators = MoveTemp(DesiredOperators);
}

void AGKitCameraDirector::InitializeFor(APlayerController* PC)
{
	Super::InitializeFor(PC);
	if (!IsValid(PC)) return;

	if (UWorld* World = PC->GetWorld())
	{
		if (UWorldPartition* WorldPartition = World->GetWorldPartition();
			WorldPartition && WorldPartition->IsStreamingEnabled() && PC->IsStreamingSourceEnabled())
		{
			UE_LOG(LogGKitCameraDirector, Warning,
				TEXT("GKit Camera: Native PlayerController World Partition Streaming Source is enabled.\n\n")
				TEXT("GKit camera rigs may use a ViewTarget whose actor transform does not represent the possessed Pawn or the rendered camera position.\n\n")
				TEXT("For reliable pawn-based streaming, disable the native PlayerController Streaming Source and add a World Partition Streaming Source Component to your Pawn.\n\n")
				TEXT("GKit does not manage World Partition streaming sources automatically."));
		}
	}

	PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessionChanged);
	PC->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleControllerEndPlay);
	UpdatePossession();
}

void AGKitCameraDirector::BeginPlay()
{
	Super::BeginPlay();
	UpdatePossession();
	ResolveView();
}

void AGKitCameraDirector::BindPawn(APawn* Pawn)
{
	if (UGKitCameraSyncComponent* Previous = PossessedSync.Get()) Previous->UnbindCameraDirector(this);
	PossessedSync.Reset();
	PossessedPawn = Pawn;
	if (UGKitCameraSyncComponent* Sync = FindSync(Pawn))
	{
		PossessedSync = Sync;
		Sync->BindCameraDirector(this);
	}
}

void AGKitCameraDirector::CancelPossessionCheck()
{
	if (PossessionTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(PossessionTicker);
	PossessionTicker.Reset();
	bPendingPossession = false;
}

void AGKitCameraDirector::HandlePossessionChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (OldPawn == NewPawn) return;
	if (IsValid(NewPawn))
	{
		CancelPossessionCheck();
		UpdatePossession();
		ResolveView();
		return;
	}
	CancelPossessionCheck();
	bPendingPossession = true;
	PossessionTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::CompletePendingPossession), 0.0f);
}

bool AGKitCameraDirector::CompletePendingPossession(float)
{
	PossessionTicker.Reset();
	if (!bPendingPossession || bEnding) return false;
	bPendingPossession = false;
	UpdatePossession();
	ResolveView();
	return false;
}

void AGKitCameraDirector::UpdatePossession()
{
	APlayerController* Controller = LocalController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!IsValid(Pawn)) Pawn = nullptr;
	if (PossessedPawn.Get() == Pawn) return;
	BindPawn(Pawn);
	BasePawn.Reset();
	BaseCamera = FCameraRequest();
	if (IsValid(Pawn))
	{
		FCameraRequest ResolvedBase;
		ResolveBaseCamera(ResolvedBase);
	}
	TArray<FGuid> InvalidCurrentPawnRequests;
	for (const FGuid& Handle : RequestOrder)
	{
		FCameraRequest* Request = Requests.Find(Handle);
		if (!Request || !Request->bCurrentPawn) continue;
		if (!IsValid(Pawn))
		{
			// Keep the current-Pawn request handle, but release the old Pawn and rig immediately.
			Request->Source.Reset();
			Request->Camera.Reset();
			Request->ExplicitPawn.Reset();
			Request->EffectiveState = FRuntimeCameraState();
			Request->bUseOperator = false;
			continue;
		}
		AActor* Source = Pawn;
		UCameraComponent* Camera = nullptr;
		if (!ResolveCamera(Pawn, nullptr, Camera))
		{
			if (BaseCamera.ExplicitPawn.Get() == Pawn && BaseCamera.bUseOperator
				&& BaseCamera.Source.IsValid() && BaseCamera.Camera.IsValid())
			{
				Source = BaseCamera.Source.Get();
				Camera = BaseCamera.Camera.Get();
			}
			else if (DefaultRigClass)
			{
				UGKitCameraOperatorComponent* PawnOperator = FindOperator(Pawn);
				if (IsOperatorReconstructionPending(Pawn)
					|| (PawnOperator && PawnOperator->IsCameraReferenceRecoveryPending()))
				{
					continue;
				}
				FActorSpawnParameters Parameters;
				Parameters.Owner = Controller;
				Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Source = GetWorld()->SpawnActor<AActor>(DefaultRigClass, Pawn->GetActorLocation(), FRotator::ZeroRotator, Parameters);
				UGKitCameraOperatorComponent* SpawnedOperator = IsValid(Source) ? FindOperator(Source) : nullptr;
				Camera = SpawnedOperator ? SpawnedOperator->GetCamera() : nullptr;
				if (!SpawnedOperator || !IsValid(Camera))
				{
					if (IsValid(Source)) Source->Destroy();
					InvalidCurrentPawnRequests.Add(Handle);
					continue;
				}
				OwnedRigs.Add(Source);
				LogFallbackRigSpawn(TEXT("UpdatePossession"), TEXT("Possessed Pawn has no usable camera source after recovery checks"),
					Pawn, BaseCamera.Source.Get(), Source, SpawnedOperator, Camera);
				SpawnedOperator->InitializeForPawn(Pawn, Controller, true);
				if (UGKitCameraTrackingComponent* Anchor = SpawnedOperator->GetAnchor()) Anchor->SetTargetActor(Pawn, true);
			}
			else
			{
				Source = Pawn;
				Camera = nullptr; // Use the Pawn's CalcCamera fallback when it has no declared source.
			}
		}
		Request->Source = Source;
		Request->Camera = Camera;
		Request->bUseCalcCamera = !IsValid(Camera) && Cast<APawn>(Source) != nullptr;
		Request->ExplicitPawn = Pawn;
		UGKitCameraOperatorComponent* Operator = FindOperator(Source);
		Request->bUseOperator = IsValid(Operator);
		if (Request->bUseOperator)
		{
			FRuntimeCameraState Base = BaseCamera.Source.Get() == Source
				? BaseCamera.EffectiveState : CaptureRuntimeState(Operator);
			if (Request->Activation.AnchorAction == EGKitCameraTargetAction::Keep
				&& !Base.Anchor.bSet && Operator->GetAnchor())
			{
				Base.Anchor.bSet = true;
				Base.Anchor.Actor = Pawn;
			}
			if (!PrepareRuntimeState(Operator, Base, Request->Activation, Request->EffectiveState))
			{
				InvalidCurrentPawnRequests.Add(Handle);
				continue;
			}
		}
		else if (Request->Activation.AnchorAction != EGKitCameraTargetAction::Keep
			|| Request->Activation.FocusAction != EGKitCameraTargetAction::Keep)
		{
			InvalidCurrentPawnRequests.Add(Handle);
		}
	}
	bDeferringShotEndEvents = true;
	for (const FGuid& Handle : InvalidCurrentPawnRequests)
	{
		FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
			EGKitCameraReturnMode::Resume, false);
	}
	bDeferringShotEndEvents = false;
	UpdateCameraSync();
	OnCameraPossessionResolved.Broadcast(Pawn);
	FlushCameraShotEndEvents();
}

void AGKitCameraDirector::DoUpdateCamera(const float DeltaTime)
{
	TryRestoreBaseCameraFromGameplayFallback();

	bool bHasInvalidRequest = false;
	for (const TPair<FGuid, FCameraRequest>& RequestEntry : Requests)
	{
		const FCameraRequest& Request = RequestEntry.Value;
		if (!Request.Source.IsValid()
			|| (Request.Camera.IsValid() ? Request.Camera->GetOwner() != Request.Source.Get() : !Request.bUseCalcCamera))
		{
			bHasInvalidRequest = true;
			break;
		}
	}
	if (bHasInvalidRequest && !IsExternalCameraControlActive()) ResolveView();
	if (!IsExternalCameraControlActive() && ActiveSource.IsValid()
		&& GetViewTarget() != ActiveSource.Get() && PendingViewTarget.Target != ActiveSource.Get())
	{
		// A Sequence Camera Cut may have replaced the ViewTarget. Once its session ends, return to the Director request.
		ResolveView();
	}
	if (!IsExternalCameraControlActive() && ActiveSource.IsValid() && !ActiveCamera.IsValid())
	{
		const FCameraRequest* ActiveRequest = ActiveHandle.IsValid() ? Requests.Find(ActiveHandle) : nullptr;
		const bool bUsesCalcCamera = ActiveRequest ? ActiveRequest->bUseCalcCamera : BaseCamera.bUseCalcCamera;
		if (!bUsesCalcCamera) ResolveView();
	}
	RefreshOperatorEvaluationOwnership();
	if (!IsExternalCameraControlActive())
	{
		if (UGKitCameraOperatorComponent* Operator = GetActiveOperator()) Operator->Evaluate(DeltaTime);
		if (bTransitionPending && PendingViewTarget.Target == ActiveSource.Get()
			&& !BlendParams.bLockOutgoing && IsValid(ViewTarget.Target)
			&& ViewTarget.Target != ActiveSource.Get())
		{
			if (UGKitCameraOperatorComponent* OutgoingOperator = FindOperator(ViewTarget.Target))
				OutgoingOperator->Evaluate(DeltaTime);
		}
		UpdateCameraSync();
	}
	Super::DoUpdateCamera(DeltaTime);
	const FMinimalViewInfo& POV = GetCameraCacheView();
	bHasPOV = !POV.Location.ContainsNaN() && !POV.Rotation.ContainsNaN();
	if (bTransitionPending && BlendTimeToGo <= 0.0f && !PendingViewTarget.Target)
	{
		bTransitionPending = false;
		bHasLockedOutgoingPOV = false;
		LockedOutgoingSource.Reset();
		OnTransitionCompleted.Broadcast(TransitionHandle, ActiveSource.Get(), TransitionRevision);
		RefreshOperatorEvaluationOwnership();
		PruneOwnedRigs();
	}

	TArray<FGuid> NewlyActivatedShots;
	for (TPair<FGuid, FCameraShotState>& ShotEntry : CameraShots)
	{
		const FGuid Handle = ShotEntry.Key;
		const bool bIsActiveView = ActiveHandle == Handle
			&& GetViewTarget() == ActiveSource.Get() && IsCameraTransitionComplete(Handle);
		if (bIsActiveView && !ShotEntry.Value.bActivated)
		{
			ShotEntry.Value.bActivated = true;
			NewlyActivatedShots.Add(Handle);
		}
	}
	for (const FGuid& Handle : NewlyActivatedShots)
	{
		if (CameraShots.Contains(Handle)) OnCameraShotActivated.Broadcast(Handle);
	}

	TArray<FGuid> CompletedShots;
	for (TPair<FGuid, FCameraShotState>& ShotEntry : CameraShots)
	{
		FCameraShotState& Shot = ShotEntry.Value;
		if (Shot.bHoldUntilReleased || !Shot.bActivated || NewlyActivatedShots.Contains(Shot.Handle)) continue;
		const bool bIsActiveView = ActiveHandle == Shot.Handle
			&& GetViewTarget() == ActiveSource.Get() && IsCameraTransitionComplete(Shot.Handle);
		if (!bIsActiveView) continue;
		Shot.RemainingHoldSeconds = FMath::Max(0.0, Shot.RemainingHoldSeconds - FMath::Max(0.0, static_cast<double>(DeltaTime)));
		if (Shot.RemainingHoldSeconds <= 0.0) CompletedShots.Add(Shot.Handle);
	}
	for (const FGuid& Handle : CompletedShots)
	{
		FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Completed, nullptr,
			EGKitCameraReturnMode::Resume, true);
	}
}

void AGKitCameraDirector::DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos)
{
	Super::DisplayDebug(Canvas, DebugDisplay, YL, YPos);
	if (!Canvas || !DebugDisplay.IsDisplayOn(NAME_Camera)) return;
	if (bDrawDirectorDebug && GEngine && GEngine->GetSmallFont())
	{
		const FString DirectorState = FString::Printf(TEXT("GKit Camera: handle=%s source=%s actual ViewTarget=%s external=%d shots=%d session=%s blend=%s return=%s"),
			*ActiveHandle.ToString(), *GetNameSafe(ActiveSource.Get()), *GetNameSafe(GetViewTarget()),
			ExternalTokens.Num(), CameraShots.Num(), *ActiveCinematicSessionHandle.ToString(),
			bTransitionPending ? TEXT("active") : TEXT("idle"),
			PendingReturnMode == EGKitCameraReturnMode::Resume ? TEXT("Resume") : TEXT("Reinitialize"));
		Canvas->DrawText(GEngine->GetSmallFont(), DirectorState, 12.0f, YPos);
		YPos += YL;
		const UGKitCameraOperatorComponent* DebugOperator = FindOperator(ActiveSource.Get());
		const FRotator ControlRotation = LocalController() ? LocalController()->GetControlRotation() : FRotator::ZeroRotator;
		const FRotator LogicalRotation = DebugOperator ? DebugOperator->GetLogicalLookRotation() : FRotator::ZeroRotator;
		const FRotator RigRotation = DebugOperator ? DebugOperator->GetFinalCameraRotation() : FRotator::ZeroRotator;
		const FRotator RenderedRotation = GetCameraViewRotation();
		const FString RotationState = FString::Printf(TEXT("AimSource=%d Control=%s Logical=%s RigFinal=%s Rendered=%s"),
			DebugOperator ? static_cast<int32>(DebugOperator->GetAimMode()) : INDEX_NONE,
			*ControlRotation.ToCompactString(), *LogicalRotation.ToCompactString(),
			*RigRotation.ToCompactString(), *RenderedRotation.ToCompactString());
		Canvas->DrawText(GEngine->GetSmallFont(), RotationState, 12.0f, YPos);
		YPos += YL;
	}
	if (IsExternalCameraControlActive() || GetViewTarget() != ActiveSource.Get()) return;
	const UGKitCameraOperatorComponent* Operator = GetActiveOperator();
	if (!IsValid(Operator)) return;
	const UGKitCameraConstraintsComposerComponent* Composer = Operator->GetConstraintsComposer();
	const UGKitCameraTrackingComponent* AimTarget = Operator->GetAimTarget();
	if (!IsValid(Composer) || !Composer->bDrawDebug || !IsValid(AimTarget) || !AimTarget->HasValidTrackingSource()) return;
	Composer->DrawDebugOverlay(Canvas, Operator->GetCamera(), AimTarget->GetResolvedWorldTransform().GetLocation());
}

void AGKitCameraDirector::UpdateViewTarget(FTViewTarget& OutVT, const float DeltaTime)
{
	if (bHasLockedOutgoingPOV && &OutVT == &ViewTarget && OutVT.Target == LockedOutgoingSource.Get())
	{
		OutVT.POV = LockedOutgoingPOV;
		return;
	}
	if (AActor* TargetActor = OutVT.Target; IsValid(TargetActor))
	{
		UCameraComponent* Camera = nullptr;
		if (TargetActor == ActiveSource.Get()) Camera = ActiveCamera.Get();
		else if (const TWeakObjectPtr<UCameraComponent>* Registered = RegisteredSources.Find(TargetActor)) Camera = Registered->Get();
		if (IsValid(Camera) && Camera->GetOwner() == TargetActor)
		{
			Camera->GetCameraView(DeltaTime, OutVT.POV);
			return;
		}
	}
	Super::UpdateViewTarget(OutVT, DeltaTime);
}

void AGKitCameraDirector::HandleSourceEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (!Actor) return;
	TArray<FGuid> CameraHandlesEndingWithSource;
	for (const TPair<FGuid, FCreatedCameraResource>& Pair : CreatedCameraResources)
		if (Pair.Value.Source.Get(true) == Actor) CameraHandlesEndingWithSource.Add(Pair.Key);
	for (const FGuid& CameraHandle : CameraHandlesEndingWithSource)
	{
		const TWeakObjectPtr<UGKitMoveCameraAsyncAction> Move = ActiveCameraMoves.FindRef(CameraHandle);
		if (FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle))
			Resource->bReleaseRequested = true;
		if (UGKitMoveCameraAsyncAction* Action = Move.Get()) Action->Cancel();
		CreatedCameraResources.Remove(CameraHandle);
		ActiveCameraMoves.Remove(CameraHandle);
	}
	OwnedRigs.Remove(Actor);
	if (Actor == ViewTarget.Target || Actor == PendingViewTarget.Target)
	{
		if (bTransitionPending) OnTransitionInterrupted.Broadcast(TransitionHandle, TransitionRevision);
		bTransitionPending = false;
		bHasLockedOutgoingPOV = false;
		LockedOutgoingSource.Reset();
	}
	if (PossessedPawn.Get(true) == Actor) BindPawn(nullptr);
	RegisteredSources.Remove(Actor);
	Operators.Remove(Actor);
	OperatorReconstructionGraceFrames.Remove(Actor);
	const auto StateReferencesActor = [Actor](const FRuntimeCameraState& State)
	{
		return State.Anchor.Actor.Get(true) == Actor || State.Focus.Actor.Get(true) == Actor
			|| (State.Anchor.Component.Get(true) && State.Anchor.Component->GetOwner() == Actor)
			|| (State.Focus.Component.Get(true) && State.Focus.Component->GetOwner() == Actor);
	};
	const auto ActivationReferencesActor = [Actor](const FRuntimeActivation& Activation)
	{
		const auto TargetReferencesActor = [Actor](const FRuntimeTarget& Target)
		{
			return Target.Actor.Get(true) == Actor
				|| (Target.Component.Get(true) && Target.Component->GetOwner() == Actor);
		};
		return (Activation.AnchorAction == EGKitCameraTargetAction::Set && TargetReferencesActor(Activation.Anchor))
			|| (Activation.FocusAction == EGKitCameraTargetAction::Set && TargetReferencesActor(Activation.Focus));
	};
	TArray<FGuid> RequestsToFinalize;
	for (const FGuid& Handle : RequestOrder)
	{
		const FCameraRequest* Request = Requests.Find(Handle);
		if (!Request)
		{
			RequestsToFinalize.Add(Handle);
			continue;
		}
		const bool bReferencesActor = Request->Source.Get(true) == Actor || Request->LifecycleOwner.Get(true) == Actor
			|| Request->ExplicitPawn.Get(true) == Actor
			|| StateReferencesActor(Request->EffectiveState) || ActivationReferencesActor(Request->Activation);
		if (bReferencesActor) RequestsToFinalize.Add(Handle);
	}
	bDeferringShotEndEvents = true;
	for (const FGuid& Handle : RequestsToFinalize)
	{
		FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
			EGKitCameraReturnMode::Resume, false);
	}
	bDeferringShotEndEvents = false;
	if (BaseCamera.Source.Get(true) == Actor || BasePawn.Get(true) == Actor || StateReferencesActor(BaseCamera.EffectiveState))
	{
		BaseCamera = FCameraRequest();
		BasePawn.Reset();
	}
	if (LockedOutgoingSource.Get(true) == Actor)
	{
		bHasLockedOutgoingPOV = false;
		LockedOutgoingSource.Reset();
	}
	ResolveView();
	FlushCameraShotEndEvents();
}

void AGKitCameraDirector::HandleControllerEndPlay(AActor*, EEndPlayReason::Type)
{
	CancelPossessionCheck();
	BindPawn(nullptr);
	BasePawn.Reset();
	BaseCamera = FCameraRequest();
	ResolveView();
}

void AGKitCameraDirector::RefreshObservedActors()
{
	TSet<TWeakObjectPtr<AActor>> Desired;
	const auto Add = [&Desired](AActor* Actor) { if (IsValid(Actor)) Desired.Add(Actor); };
	Add(PossessedPawn.Get());
	Add(BaseCamera.Source.Get());
	Add(BaseCamera.EffectiveState.Anchor.Actor.Get());
	Add(BaseCamera.EffectiveState.Focus.Actor.Get());
	if (BaseCamera.EffectiveState.Anchor.Component.IsValid()) Add(BaseCamera.EffectiveState.Anchor.Component->GetOwner());
	if (BaseCamera.EffectiveState.Focus.Component.IsValid()) Add(BaseCamera.EffectiveState.Focus.Component->GetOwner());
	for (const auto& Pair : RegisteredSources) Add(Pair.Key.Get());
	for (const FGuid& Handle : RequestOrder)
	{
		if (const FCameraRequest* Request = Requests.Find(Handle))
		{
			Add(Request->Source.Get());
			Add(Request->LifecycleOwner.Get());
			Add(Request->ExplicitPawn.Get());
			Add(Request->EffectiveState.Anchor.Actor.Get());
			Add(Request->EffectiveState.Focus.Actor.Get());
			if (Request->Activation.AnchorAction == EGKitCameraTargetAction::Set)
				Add(Request->Activation.Anchor.Actor.Get());
			if (Request->Activation.FocusAction == EGKitCameraTargetAction::Set)
				Add(Request->Activation.Focus.Actor.Get());
			if (Request->EffectiveState.Anchor.Component.IsValid()) Add(Request->EffectiveState.Anchor.Component->GetOwner());
			if (Request->EffectiveState.Focus.Component.IsValid()) Add(Request->EffectiveState.Focus.Component->GetOwner());
			if (Request->Activation.AnchorAction == EGKitCameraTargetAction::Set && Request->Activation.Anchor.Component.IsValid())
				Add(Request->Activation.Anchor.Component->GetOwner());
			if (Request->Activation.FocusAction == EGKitCameraTargetAction::Set && Request->Activation.Focus.Component.IsValid())
				Add(Request->Activation.Focus.Component->GetOwner());
		}
	}
	for (const TWeakObjectPtr<AActor>& Actor : ObservedActors)
		if (Actor.IsValid() && !Desired.Contains(Actor)) Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
	for (const TWeakObjectPtr<AActor>& Actor : Desired)
		if (Actor.IsValid()) Actor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleSourceEndPlay);
	ObservedActors = MoveTemp(Desired);
}

void AGKitCameraDirector::PruneOwnedRigs()
{
	for (int32 Index = OwnedRigs.Num() - 1; Index >= 0; --Index)
	{
		AActor* Rig = OwnedRigs[Index];
		if (!IsValid(Rig)) { OwnedRigs.RemoveAt(Index); continue; }
		if (IsRigInUse(Rig)) continue;
		TArray<FGuid> ResourcesToRemove;
		bool bHasUnreleasedResource = false;
		for (const TPair<FGuid, FCreatedCameraResource>& Pair : CreatedCameraResources)
		{
			if (Pair.Value.Source.Get() != Rig) continue;
			if (!Pair.Value.bReleaseRequested) bHasUnreleasedResource = true;
			else ResourcesToRemove.Add(Pair.Key);
		}
		if (bHasUnreleasedResource) continue;
		for (const FGuid& CameraHandle : ResourcesToRemove)
		{
			const TWeakObjectPtr<UGKitMoveCameraAsyncAction> Move = ActiveCameraMoves.FindRef(CameraHandle);
			if (FCreatedCameraResource* Resource = CreatedCameraResources.Find(CameraHandle))
				Resource->bReleaseRequested = true;
			if (UGKitMoveCameraAsyncAction* Action = Move.Get()) Action->Cancel();
			CreatedCameraResources.Remove(CameraHandle);
			ActiveCameraMoves.Remove(CameraHandle);
		}
		Rig->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
		Operators.Remove(Rig);
		OperatorReconstructionGraceFrames.Remove(Rig);
		RegisteredSources.Remove(Rig);
		OwnedRigs.RemoveAt(Index);
		Rig->Destroy();
	}
}

void AGKitCameraDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnding = true;
	CancelPossessionCheck();
	if (ActiveCinematicSessionHandle.IsValid()) StopCinematic(ActiveCinematicSessionHandle);
	TArray<TWeakObjectPtr<UGKitMoveCameraAsyncAction>> ActiveMoves;
	for (const TPair<FGuid, TWeakObjectPtr<UGKitMoveCameraAsyncAction>>& Pair : ActiveCameraMoves)
		ActiveMoves.Add(Pair.Value);
	ActiveCameraMoves.Reset();
	for (const TWeakObjectPtr<UGKitMoveCameraAsyncAction>& Move : ActiveMoves)
		if (UGKitMoveCameraAsyncAction* Action = Move.Get()) Action->Cancel();
	CreatedCameraResources.Reset();
	for (const TWeakObjectPtr<UGKitCameraOperatorComponent>& Operator : DirectorEvaluatedOperators)
		if (UGKitCameraOperatorComponent* Evaluated = Operator.Get()) Evaluated->SetDirectorEvaluationEnabled(false);
	DirectorEvaluatedOperators.Reset();
	TArray<FGuid> RequestHandles = RequestOrder;
	for (const TPair<FGuid, FCameraRequest>& Request : Requests) RequestHandles.AddUnique(Request.Key);
	for (const TPair<FGuid, FCameraShotState>& Shot : CameraShots) RequestHandles.AddUnique(Shot.Key);
	bDeferringShotEndEvents = true;
	for (const FGuid& Handle : RequestHandles)
	{
		FinalizeCameraRequest(Handle, EGKitCameraShotEndReason::Interrupted, nullptr,
			EGKitCameraReturnMode::Resume, false);
	}
	bDeferringShotEndEvents = false;
	FlushCameraShotEndEvents();
	if (PCOwner)
	{
		PCOwner->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessionChanged);
		PCOwner->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleControllerEndPlay);
	}
	BindPawn(nullptr);
	for (const TWeakObjectPtr<AActor>& Actor : ObservedActors)
		if (Actor.IsValid()) Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleSourceEndPlay);
	ObservedActors.Reset();
	ExternalTokens.Reset();
	Requests.Reset();
	RequestOrder.Reset();
	ActiveCameraMoves.Reset();
	CreatedCameraResources.Reset();
	RegisteredSources.Reset();
	Operators.Reset();
	OperatorReconstructionGraceFrames.Reset();
	ActiveSource.Reset();
	ActiveCamera.Reset();
	LockedOutgoingSource.Reset();
	bHasLockedOutgoingPOV = false;
	BaseCamera = FCameraRequest();
	CameraShots.Reset();
	PendingCameraShotEndEvents.Reset();
	const TArray<TObjectPtr<AActor>> Retiring = MoveTemp(OwnedRigs);
	OwnedRigs.Reset();
	for (AActor* Rig : Retiring) if (IsValid(Rig)) Rig->Destroy();
	Super::EndPlay(Reason);
}
