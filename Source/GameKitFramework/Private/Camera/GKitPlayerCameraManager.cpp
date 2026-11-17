#include "Camera/GKitPlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Camera/GKitTargetCameraActor.h"

namespace
{
	void PrepareCameraActor(AActor* Actor, const float DeltaTime)
	{
		if (AGKitTargetCameraActor* TargetCamera = Cast<AGKitTargetCameraActor>(Actor))
		{
			TargetCamera->UpdateCameraSource(DeltaTime);
		}
	}

	bool IsUsableCameraActor(const AActor* Actor)
	{
		const AGKitTargetCameraActor* TargetCamera = Cast<AGKitTargetCameraActor>(Actor);
		return IsValid(Actor) && (!TargetCamera || TargetCamera->HasValidTarget());
	}
}

AGKitPlayerCameraManager::AGKitPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultViewTransition.BlendTime = 0.35f;
	DefaultViewTransition.BlendFunction = VTBlend_Cubic;
}

void AGKitPlayerCameraManager::ApplyViewTarget(AActor* Source, const int64 Revision, const FViewTargetTransitionParams& Transition)
{
	if (IsValid(Source) && !IsCameraSourceRegistered(Source))
	{
		RegisterCameraSource(Source);
	}
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	bExternalCameraControl = false;
	ExpectedViewTarget = IsValid(Source) ? Source : nullptr;
	if (IsValid(Source))
	{
		FViewTargetTransitionParams EffectiveTransition = Transition;
		if (!bHasValidPOV)
		{
			EffectiveTransition.BlendTime = 0.0f;
		}
		SetViewTarget(Source, EffectiveTransition);
	}
}

bool AGKitPlayerCameraManager::RegisterCameraSource(AActor* SourceActor, UCameraComponent* CameraComponent)
{
	if (!IsValid(SourceActor) || SourceActor->GetWorld() != GetWorld()
		|| (CameraComponent && (!IsValid(CameraComponent) || CameraComponent->GetOwner() != SourceActor || CameraComponent->GetWorld() != GetWorld())))
	{
		return false;
	}

	const TWeakObjectPtr<AActor> Key(SourceActor);
	const bool bWasRegistered = RegisteredCameraSources.Contains(Key);
	RegisteredCameraSources.Add(Key, IsValid(CameraComponent) ? CameraComponent : nullptr);
	if (!bWasRegistered)
	{
		SourceActor->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	}
	return true;
}

bool AGKitPlayerCameraManager::UnregisterCameraSource(AActor* SourceActor)
{
	if (!IsValid(SourceActor) || SourceActor == GetViewTarget() || SourceActor == PendingViewTarget.Target)
	{
		return false;
	}
	SourceActor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	return RegisteredCameraSources.Remove(TWeakObjectPtr<AActor>(SourceActor)) > 0;
}

bool AGKitPlayerCameraManager::IsCameraSourceRegistered(AActor* SourceActor) const
{
	return IsValid(SourceActor) && RegisteredCameraSources.Contains(TWeakObjectPtr<AActor>(SourceActor));
}

void AGKitPlayerCameraManager::BeginExternalCameraControl(const int64 Revision)
{
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	ExpectedViewTarget.Reset();
	bExternalCameraControl = true;
}

void AGKitPlayerCameraManager::InvalidateViewTarget(const int64 Revision)
{
	ExpectedRevision = Revision;
	EvaluatedRevision = INDEX_NONE;
	ExpectedViewTarget.Reset();
	bExternalCameraControl = false;
}

bool AGKitPlayerCameraManager::IsCameraViewReady(const int64 Revision) const
{
	if (Revision != ExpectedRevision || EvaluatedRevision != Revision || !bHasValidPOV || !IsValid(GetViewTarget()))
	{
		return false;
	}
	if (bExternalCameraControl)
	{
		return true;
	}
	const AActor* Expected = ExpectedViewTarget.Get();
	return IsValid(Expected) && (GetViewTarget() == Expected || PendingViewTarget.Target == Expected);
}

bool AGKitPlayerCameraManager::IsCameraTransitionComplete(const int64 Revision) const
{
	if (!IsCameraViewReady(Revision) || BlendTimeToGo > 0.f || PendingViewTarget.Target)
	{
		return false;
	}
	return bExternalCameraControl || ViewTarget.Target == ExpectedViewTarget.Get();
}

FString AGKitPlayerCameraManager::GetReadinessDiagnostic(const int64 Revision) const
{
	const FMinimalViewInfo& POV = GetCameraCacheView();
	return FString::Printf(
		TEXT("revision=%lld expectedRevision=%lld evaluatedRevision=%lld validPOV=%d external=%d expected=%s current=%s pending=%s blendRemaining=%.3f POV=(%s FOV=%.2f)"),
		static_cast<long long>(Revision), static_cast<long long>(ExpectedRevision),
		static_cast<long long>(EvaluatedRevision), bHasValidPOV, bExternalCameraControl,
		*GetNameSafe(ExpectedViewTarget.Get()), *GetNameSafe(ViewTarget.Target),
		*GetNameSafe(PendingViewTarget.Target), BlendTimeToGo, *POV.Location.ToCompactString(), POV.FOV);
}

void AGKitPlayerCameraManager::DoUpdateCamera(const float DeltaTime)
{
	PrepareCameraActor(ViewTarget.Target, DeltaTime);
	if (PendingViewTarget.Target != ViewTarget.Target)
	{
		PrepareCameraActor(PendingViewTarget.Target, DeltaTime);
	}
	Super::DoUpdateCamera(DeltaTime);

	const FMinimalViewInfo& POV = GetCameraCacheView();
	bHasValidPOV = !POV.Location.ContainsNaN() && !POV.Rotation.ContainsNaN()
		&& FMath::IsFinite(POV.FOV)
		&& (bExternalCameraControl ? IsUsableCameraActor(GetViewTarget()) : IsUsableCameraActor(ExpectedViewTarget.Get()));
	EvaluatedRevision = bHasValidPOV ? ExpectedRevision : INDEX_NONE;
}

void AGKitPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, const float DeltaTime)
{
	if (IsValid(OutVT.Target))
	{
		if (const TWeakObjectPtr<UCameraComponent>* RegisteredCamera = RegisteredCameraSources.Find(TWeakObjectPtr<AActor>(OutVT.Target)))
		{
			if (UCameraComponent* Camera = RegisteredCamera->Get(); IsValid(Camera) && Camera->GetOwner() == OutVT.Target)
			{
				Camera->GetCameraView(DeltaTime, OutVT.POV);
				return;
			}
		}
	}
	Super::UpdateViewTarget(OutVT, DeltaTime);
}

void AGKitPlayerCameraManager::HandleCameraSourceEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	if (IsValid(Actor))
	{
		Actor->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCameraSourceEndPlay);
	}
	RegisteredCameraSources.Remove(TWeakObjectPtr<AActor>(Actor));
}
