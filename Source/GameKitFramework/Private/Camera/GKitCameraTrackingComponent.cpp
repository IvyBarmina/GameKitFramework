#include "Camera/GKitCameraTrackingComponent.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"

UGKitCameraTrackingComponent::UGKitCameraTrackingComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitCameraTrackingComponent::BeginPlay()
{
	Super::BeginPlay();
	AuthoredWorldRotation = GetComponentQuat();
	bHasAuthoredWorldRotation = !AuthoredWorldRotation.ContainsNaN();
}

void UGKitCameraTrackingComponent::InvalidateFilter(const bool bSnap)
{
	// Keep the last resolved transform when a source changes without a snap so the
	// next evaluation can damp from the current camera anchor to the new source.
	if (bSnap) bInitialized = false;
	bSnapPending = bSnap;
	bReturningLookAhead = false;
	CurrentLookAheadOffset = FVector::ZeroVector;
	StopReturnStartOffset = FVector::ZeroVector;
	StopReturnElapsed = 0.0f;
	LastEvaluatedFrame = MAX_uint64;
}

void UGKitCameraTrackingComponent::SetTargetActor(AActor* NewTarget, const bool bSnap)
{
	TargetActor = IsValid(NewTarget) ? NewTarget : nullptr;
	TargetComponent = IsValid(NewTarget) ? NewTarget->GetRootComponent() : nullptr;
	TrackingSource = EGKitCameraTrackingSource::Actor;
	InvalidateFilter(bSnap);
}

void UGKitCameraTrackingComponent::SetTargetComponent(USceneComponent* NewTarget, const FName Socket, const bool bSnap)
{
	TargetComponent = IsValid(NewTarget) ? NewTarget : nullptr;
	TargetActor = IsValid(NewTarget) ? NewTarget->GetOwner() : nullptr;
	TargetSocket = Socket;
	TrackingSource = Socket.IsNone() ? EGKitCameraTrackingSource::Component : EGKitCameraTrackingSource::Socket;
	InvalidateFilter(bSnap);
}

void UGKitCameraTrackingComponent::SetWorldPoint(const FVector NewWorldPoint, const bool bSnap)
{
	if (NewWorldPoint.ContainsNaN()) return;
	WorldPoint = NewWorldPoint;
	TrackingSource = EGKitCameraTrackingSource::WorldPoint;
	TargetActor = nullptr;
	TargetComponent = nullptr;
	TargetSocket = NAME_None;
	InvalidateFilter(bSnap);
}

void UGKitCameraTrackingComponent::SetTrackingSettings(const FGKitCameraTrackingSettings& NewSettings, const bool bSnap)
{
	TrackingSettings = NewSettings;
	if (bSnap) SnapToTarget();
}

void UGKitCameraTrackingComponent::SnapToTarget()
{
	bSnapPending = true;
	bInitialized = false;
	CurrentLookAheadOffset = FVector::ZeroVector;
	StopReturnStartOffset = FVector::ZeroVector;
	StopReturnElapsed = 0.0f;
	bReturningLookAhead = false;
	LastEvaluatedFrame = MAX_uint64;
}

bool UGKitCameraTrackingComponent::ResolveSource(FTransform& OutTransform, FVector& OutVelocity) const
{
	OutTransform = FTransform::Identity;
	OutVelocity = FVector::ZeroVector;
	if (TrackingSource == EGKitCameraTrackingSource::WorldPoint)
	{
		if (WorldPoint.ContainsNaN()) return false;
		OutTransform.SetLocation(WorldPoint);
		return true;
	}

	if (!IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()) return false;
	OutVelocity = TargetActor->GetVelocity();
	USceneComponent* Component = TargetComponent;
	if (!IsValid(Component)) Component = TargetActor->GetRootComponent();
	if (!IsValid(Component))
	{
		OutTransform = TargetActor->GetActorTransform();
		return true;
	}

	if (TrackingSource == EGKitCameraTrackingSource::Socket && !TargetSocket.IsNone())
	{
		if (!Component->DoesSocketExist(TargetSocket)) return false;
		OutTransform = Component->GetSocketTransform(TargetSocket, RTS_World);
	}
	else
	{
		OutTransform = Component->GetComponentTransform();
	}
	return !OutTransform.ContainsNaN();
}

bool UGKitCameraTrackingComponent::HasValidTrackingSource() const
{
	FTransform Transform;
	FVector Velocity;
	return ResolveSource(Transform, Velocity);
}

FTransform UGKitCameraTrackingComponent::EvaluateTracking(const float DeltaTime, const bool bForceSnap)
{
	const uint64 Frame = GFrameCounter;
	if (!bForceSnap && !bSnapPending && LastEvaluatedFrame == Frame) return ResolvedWorldTransform;
	LastEvaluatedFrame = Frame;

	FTransform SourceTransform;
	FVector TargetVelocity;
	if (!ResolveSource(SourceTransform, TargetVelocity))
	{
		if (!bInitialized)
		{
			ResolvedWorldTransform = GetComponentTransform();
			bInitialized = true;
		}
		return ResolvedWorldTransform;
	}

	FTransform DesiredTransform = SourceTransform;
	const FGKitCameraTrackingSettings& Settings = TrackingSettings;
	const FQuat BaseRotation = Settings.bTrackTargetRotation
		? SourceTransform.GetRotation()
		: (bHasAuthoredWorldRotation ? AuthoredWorldRotation : GetComponentQuat());
	if (Settings.OffsetSpace == EGKitCameraOffsetSpace::TargetLocal)
	{
		DesiredTransform.AddToTranslation(SourceTransform.TransformVectorNoScale(Settings.PositionOffset));
		DesiredTransform.SetRotation((BaseRotation * Settings.RotationOffset.Quaternion()).GetNormalized());
	}
	else
	{
		DesiredTransform.AddToTranslation(Settings.PositionOffset);
		DesiredTransform.SetRotation(Settings.RotationOffset.Quaternion() * BaseRotation);
	}

	float ZoomScale = 1.0f;
	if (const FRichCurve* ZoomCurve = LookAheadByZoomCurve.GetRichCurveConst(); ZoomCurve && ZoomCurve->GetNumKeys() > 0)
	{
		ZoomScale = FMath::Clamp(ZoomCurve->Eval(NormalizedZoomAlpha, NormalizedZoomAlpha), 0.0f, 1.0f);
	}
	FVector DesiredLookAhead = (TargetVelocity * FMath::Max(0.0f, Settings.VelocityLookAheadSeconds))
		.GetClampedToMaxSize(FMath::Max(0.0f, Settings.MaximumLookAheadDistance) * ZoomScale);
	if (DesiredLookAhead.ContainsNaN()) DesiredLookAhead = FVector::ZeroVector;

	const float SafeDelta = FMath::Max(0.0f, DeltaTime);
	const bool bSnap = bForceSnap || bSnapPending || !bInitialized || SafeDelta <= 0.0f
		|| (TeleportSnapDistance > 0.0f && FVector::Dist(DesiredTransform.GetLocation(), ResolvedWorldTransform.GetLocation()) > TeleportSnapDistance);
	if (bSnap)
	{
		CurrentLookAheadOffset = DesiredLookAhead;
		StopReturnStartOffset = FVector::ZeroVector;
		StopReturnElapsed = 0.0f;
		bReturningLookAhead = false;
	}
	else if (DesiredLookAhead.IsNearlyZero())
	{
		if (!bReturningLookAhead && !CurrentLookAheadOffset.IsNearlyZero())
		{
			StopReturnStartOffset = CurrentLookAheadOffset;
			StopReturnElapsed = 0.0f;
			bReturningLookAhead = true;
		}
		if (bReturningLookAhead)
		{
			StopReturnElapsed += SafeDelta;
			const float Duration = FMath::Max(0.0f, Settings.StopReturnDuration);
			const float Alpha = Duration > 0.0f ? FMath::Clamp(StopReturnElapsed / Duration, 0.0f, 1.0f) : 1.0f;
			CurrentLookAheadOffset = FMath::Lerp(StopReturnStartOffset, FVector::ZeroVector, FMath::SmoothStep(0.0f, 1.0f, Alpha));
			if (Alpha >= 1.0f) bReturningLookAhead = false;
		}
	}
	else
	{
		bReturningLookAhead = false;
		StopReturnElapsed = 0.0f;
		const float Speed = FMath::Max(0.0f, Settings.LookAheadDampingSpeed);
		CurrentLookAheadOffset = Speed > 0.0f ? FMath::VInterpTo(CurrentLookAheadOffset, DesiredLookAhead, SafeDelta, Speed) : DesiredLookAhead;
	}

	DesiredTransform.AddToTranslation(CurrentLookAheadOffset);
	if (!bSnap)
	{
		if (Settings.PositionDampingSpeed > 0.0f)
		{
			DesiredTransform.SetLocation(FMath::VInterpTo(ResolvedWorldTransform.GetLocation(), DesiredTransform.GetLocation(), SafeDelta, Settings.PositionDampingSpeed));
		}
		if (Settings.RotationDampingSpeed > 0.0f)
		{
			DesiredTransform.SetRotation(FMath::QInterpTo(ResolvedWorldTransform.GetRotation(), DesiredTransform.GetRotation(), SafeDelta, Settings.RotationDampingSpeed));
		}
	}
	else if (!Settings.bTrackTargetRotation)
	{
		DesiredTransform.SetRotation(GetComponentQuat());
	}

	ResolvedWorldTransform = DesiredTransform;
	SetWorldLocationAndRotation(DesiredTransform.GetLocation(), DesiredTransform.GetRotation(), false, nullptr,
		bSnap ? ETeleportType::TeleportPhysics : ETeleportType::None);
	bInitialized = true;
	bSnapPending = false;
	return ResolvedWorldTransform;
}
