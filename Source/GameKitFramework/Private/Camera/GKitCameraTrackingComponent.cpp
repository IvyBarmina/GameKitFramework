#include "Camera/GKitCameraTrackingComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Actor.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraTracking, Log, All);

namespace
{
	constexpr float TrackingDebugAxisLength = 22.0f;
	constexpr float TrackingDebugLongLineStart = 35.0f;
	constexpr float TrackingDebugLongLineMaxLength = 250.0f;
	static_assert(TrackingDebugAxisLength + 5.0f < TrackingDebugLongLineStart,
		"Long tracking links must start beyond the short local axes.");
}

UGKitCameraTrackingComponent::UGKitCameraTrackingComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitCameraTrackingComponent::BeginPlay()
{
	Super::BeginPlay();
	RebaseAuthoredWorldRotation();
	if (TrackingSource == EGKitCameraTrackingSource::Actor && IsValid(TargetActor))
	{
		CapturedSourceRotation = TargetActor->GetActorQuat();
	}
	else if ((TrackingSource == EGKitCameraTrackingSource::Component || TrackingSource == EGKitCameraTrackingSource::Socket)
		&& IsValid(TargetComponent))
	{
		if (TargetSocket.IsNone()) CapturedSourceRotation = TargetComponent->GetComponentQuat();
		else if (TargetComponent->DoesSocketExist(TargetSocket)) CapturedSourceRotation = TargetComponent->GetSocketQuaternion(TargetSocket);
	}
	if (TrackingSource == EGKitCameraTrackingSource::WorldTransform)
	{
		if (WorldTransform.ContainsNaN()) WorldTransform = GetComponentTransform();
		DesiredWorldTransform = WorldTransform;
	}
}

void UGKitCameraTrackingComponent::RebaseAuthoredWorldRotation()
{
	AuthoredWorldRotation = GetComponentQuat();
}

void UGKitCameraTrackingComponent::InvalidateFilter(const bool bSnap)
{
	if (bSnap) bInitialized = false;
	bSnapPending = bSnap;
	LastEvaluatedFrame = MAX_uint64;
	CurrentLookAheadOffset = FVector::ZeroVector;
	StopReturnStartOffset = FVector::ZeroVector;
	StopReturnElapsed = 0.0f;
	bReturningLookAhead = false;
}

void UGKitCameraTrackingComponent::SetTargetActor(AActor* NewTarget, const bool bSnap)
{
	TargetActor = IsValid(NewTarget) ? NewTarget : nullptr;
	TargetComponent = nullptr;
	TargetSocket = NAME_None;
	TrackingSource = IsValid(NewTarget) ? EGKitCameraTrackingSource::Actor : EGKitCameraTrackingSource::None;
	if (IsValid(NewTarget)) CapturedSourceRotation = NewTarget->GetActorQuat();
	bWarnedInvalidSource = false;
	InvalidateFilter(bSnap);
}

void UGKitCameraTrackingComponent::SetTargetComponent(USceneComponent* NewTarget, const FName Socket, const bool bSnap)
{
	TargetComponent = IsValid(NewTarget) ? NewTarget : nullptr;
	TargetActor = IsValid(NewTarget) ? NewTarget->GetOwner() : nullptr;
	TargetSocket = Socket;
	TrackingSource = IsValid(NewTarget)
		? (Socket.IsNone() ? EGKitCameraTrackingSource::Component : EGKitCameraTrackingSource::Socket)
		: EGKitCameraTrackingSource::None;
	if (IsValid(NewTarget))
	{
		CapturedSourceRotation = Socket.IsNone() ? NewTarget->GetComponentQuat() : NewTarget->GetSocketQuaternion(Socket);
	}
	bWarnedInvalidSource = false;
	InvalidateFilter(bSnap);
}

void UGKitCameraTrackingComponent::SetWorldTransform(FTransform NewWorldTransform, const bool bSnap)
{
	if (NewWorldTransform.ContainsNaN()) return;
	const bool bAlreadyWorldDriven = TrackingSource == EGKitCameraTrackingSource::WorldTransform
		&& !TargetActor && !TargetComponent && TargetSocket.IsNone();
	WorldTransform = NewWorldTransform;
	TargetActor = nullptr;
	TargetComponent = nullptr;
	TargetSocket = NAME_None;
	TrackingSource = EGKitCameraTrackingSource::WorldTransform;
	CapturedSourceRotation = NewWorldTransform.GetRotation();
	bWarnedInvalidSource = false;
	if (bAlreadyWorldDriven && !bSnap)
	{
		// Repeated movement samples replace only the desired target. Preserve the current
		// DampedTrack state and look-ahead return instead of invalidating them every frame.
		LastEvaluatedFrame = MAX_uint64;
		return;
	}
	InvalidateFilter(bSnap);
}

FTransform UGKitCameraTrackingComponent::GetMoveStartWorldTransform() const
{
	FTransform SourceTransform;
	FVector SourceVelocity;
	const bool bHasSource = ResolveSource(SourceTransform, SourceVelocity);
	(void)SourceVelocity;
	const FTransform& VisualTransform = bInitialized
		? ResolvedWorldTransform : GetComponentTransform();
	FQuat SourceRotation = bHasSource ? SourceTransform.GetRotation() : VisualTransform.GetRotation();
	const FQuat RotationOffset = TrackingSettings.RotationOffset.Quaternion();
	if (bInitialized && TrackingSettings.RotationBinding != EGKitCameraRotationBinding::WorldFixed)
	{
		const FQuat UnoffsetRotation = TrackingSettings.OffsetSpace == EGKitCameraOffsetSpace::TargetLocal
			? (VisualTransform.GetRotation() * RotationOffset.Inverse()).GetNormalized()
			: (RotationOffset.Inverse() * VisualTransform.GetRotation()).GetNormalized();
		if (TrackingSettings.RotationBinding == EGKitCameraRotationBinding::TargetYaw)
			SourceRotation = FRotator(0.0f, UnoffsetRotation.Rotator().Yaw, 0.0f).Quaternion();
		else
			SourceRotation = UnoffsetRotation;
	}

	const FVector WorldPositionOffset = TrackingSettings.OffsetSpace == EGKitCameraOffsetSpace::TargetLocal
		? SourceRotation.RotateVector(TrackingSettings.PositionOffset)
		: TrackingSettings.PositionOffset;
	return FTransform(SourceRotation, VisualTransform.GetLocation() - WorldPositionOffset,
		VisualTransform.GetScale3D());
}

void UGKitCameraTrackingComponent::SetWorldPoint(const FVector NewWorldPoint, const bool bSnap)
{
	if (NewWorldPoint.ContainsNaN()) return;
	FTransform Transform = WorldTransform;
	Transform.SetLocation(NewWorldPoint);
	SetWorldTransform(Transform, bSnap);
}

void UGKitCameraTrackingComponent::ClearTarget(const bool bSnap)
{
	TrackingSource = EGKitCameraTrackingSource::None;
	TargetActor = nullptr;
	TargetComponent = nullptr;
	TargetSocket = NAME_None;
	bWarnedInvalidSource = false;
	InvalidateFilter(bSnap);
}

FGKitCameraTarget UGKitCameraTrackingComponent::CaptureTarget(EGKitCameraTargetAction& OutAction) const
{
	FGKitCameraTarget Result;
	OutAction = EGKitCameraTargetAction::Clear;
	switch (TrackingSource)
	{
	case EGKitCameraTrackingSource::Actor:
		if (IsValid(TargetActor)) { Result.Actor = TargetActor; OutAction = EGKitCameraTargetAction::Set; }
		break;
	case EGKitCameraTrackingSource::Component:
	case EGKitCameraTrackingSource::Socket:
		if (IsValid(TargetComponent))
		{
			Result.Actor = TargetActor;
			Result.Component = TargetComponent;
			Result.Socket = TargetSocket;
			OutAction = EGKitCameraTargetAction::Set;
		}
		break;
	case EGKitCameraTrackingSource::WorldTransform:
		Result.bUseWorldTransform = true;
		Result.WorldTransform = WorldTransform;
		OutAction = EGKitCameraTargetAction::Set;
		break;
	default:
		break;
	}
	return Result;
}

void UGKitCameraTrackingComponent::ApplyTarget(const FGKitCameraTarget& Target,
	const EGKitCameraTargetAction Action, const bool bSnap)
{
	if (Action == EGKitCameraTargetAction::Keep) return;
	if (Action == EGKitCameraTargetAction::Clear) { ClearTarget(bSnap); return; }
	if (!Target.IsValidTarget()) { UE_LOG(LogGKitCameraTracking, Warning, TEXT("Invalid target supplied to %s."), *GetNameSafe(this)); return; }
	if (Target.bUseWorldTransform) { SetWorldTransform(Target.WorldTransform, bSnap); return; }
	if (IsValid(Target.Component))
	{
		SetTargetComponent(Target.Component, Target.Socket, bSnap);
		return;
	}
	SetTargetActor(Target.Actor, bSnap);
}

void UGKitCameraTrackingComponent::SetTrackingSettings(const FGKitCameraTrackingSettings& NewSettings, const bool bSnap)
{
	TrackingSettings = NewSettings;
	if (bSnap) SnapToTarget();
}

void UGKitCameraTrackingComponent::SetNormalizedZoomAlpha(const float Value)
{
	NormalizedZoomAlpha = FMath::Clamp(Value, 0.0f, 1.0f);
}

void UGKitCameraTrackingComponent::SnapToTarget()
{
	bSnapPending = true;
	bInitialized = false;
	LastEvaluatedFrame = MAX_uint64;
	CurrentLookAheadOffset = FVector::ZeroVector;
	StopReturnStartOffset = FVector::ZeroVector;
	StopReturnElapsed = 0.0f;
	bReturningLookAhead = false;
}

bool UGKitCameraTrackingComponent::ResolveSource(FTransform& OutTransform, FVector& OutVelocity) const
{
	OutTransform = FTransform::Identity;
	OutVelocity = FVector::ZeroVector;
	switch (TrackingSource)
	{
	case EGKitCameraTrackingSource::WorldTransform:
		if (WorldTransform.ContainsNaN()) return false;
		OutTransform = WorldTransform;
		return true;
	case EGKitCameraTrackingSource::Actor:
		if (!IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()) return false;
		OutTransform = TargetActor->GetActorTransform();
		OutVelocity = TargetActor->GetVelocity();
		return !OutTransform.ContainsNaN();
	case EGKitCameraTrackingSource::Component:
	case EGKitCameraTrackingSource::Socket:
		if (!IsValid(TargetComponent) || TargetComponent->GetWorld() != GetWorld()) return false;
		if (!TargetSocket.IsNone() && !TargetComponent->DoesSocketExist(TargetSocket)) return false;
		OutTransform = TargetSocket.IsNone()
			? TargetComponent->GetComponentTransform()
			: TargetComponent->GetSocketTransform(TargetSocket, RTS_World);
		OutVelocity = IsValid(TargetActor) ? TargetActor->GetVelocity() : FVector::ZeroVector;
		return !OutTransform.ContainsNaN();
	default:
		return false;
	}
}

bool UGKitCameraTrackingComponent::HasValidTrackingSource() const
{
	FTransform Transform;
	FVector Velocity;
	return ResolveSource(Transform, Velocity);
}

FTransform UGKitCameraTrackingComponent::EvaluateTracking(const float DeltaTime, const bool bForceSnap)
{
	if (!bForceSnap && !bSnapPending && LastEvaluatedFrame == GFrameCounter) return ResolvedWorldTransform;
	LastEvaluatedFrame = GFrameCounter;

	FTransform SourceTransform;
	FVector TargetVelocity;
	if (!ResolveSource(SourceTransform, TargetVelocity))
	{
		if (TrackingSource != EGKitCameraTrackingSource::None && !bWarnedInvalidSource)
		{
			UE_LOG(LogGKitCameraTracking, Warning, TEXT("Tracking source on %s is invalid or unavailable."), *GetNameSafe(this));
			bWarnedInvalidSource = true;
		}
		if (!bInitialized)
		{
			ResolvedWorldTransform = GetComponentTransform();
			DesiredWorldTransform = ResolvedWorldTransform;
			bInitialized = true;
		}
		bSnapPending = false;
		return ResolvedWorldTransform;
	}
	bWarnedInvalidSource = false;

	const FGKitCameraTrackingSettings& Settings = TrackingSettings;
	FQuat BaseRotation = AuthoredWorldRotation;
	switch (Settings.RotationBinding)
	{
	case EGKitCameraRotationBinding::TargetYaw:
		BaseRotation = FRotator(0.0f, SourceTransform.Rotator().Yaw, 0.0f).Quaternion();
		break;
	case EGKitCameraRotationBinding::TargetRotation:
		BaseRotation = SourceTransform.GetRotation();
		break;
	case EGKitCameraRotationBinding::CaptureOnAssign:
		BaseRotation = CapturedSourceRotation;
		break;
	default:
		break;
	}
	const FQuat RotationOffset = Settings.RotationOffset.Quaternion();
	FQuat DesiredRotation = Settings.OffsetSpace == EGKitCameraOffsetSpace::TargetLocal
		? (BaseRotation * RotationOffset).GetNormalized()
		: (RotationOffset * BaseRotation).GetNormalized();
	FVector DesiredLocation = SourceTransform.GetLocation();
	DesiredLocation += Settings.OffsetSpace == EGKitCameraOffsetSpace::TargetLocal
		? SourceTransform.GetRotation().RotateVector(Settings.PositionOffset)
		: Settings.PositionOffset;

	float ZoomScale = 1.0f;
	if (const FRichCurve* Curve = LookAheadByZoomCurve.GetRichCurveConst(); Curve && Curve->GetNumKeys() > 0)
	{
		ZoomScale = FMath::Clamp(Curve->Eval(NormalizedZoomAlpha, NormalizedZoomAlpha), 0.0f, 1.0f);
	}
	FVector DesiredLookAhead = (TargetVelocity * FMath::Max(0.0f, Settings.VelocityLookAheadSeconds))
		.GetClampedToMaxSize(FMath::Max(0.0f, Settings.MaximumLookAheadDistance) * ZoomScale);
	if (DesiredLookAhead.ContainsNaN()) DesiredLookAhead = FVector::ZeroVector;

	const float SafeDelta = FMath::Max(0.0f, DeltaTime);
	const bool bSnap = bForceSnap || bSnapPending || !bInitialized
		|| (TeleportSnapDistance > 0.0f && FVector::Dist(DesiredLocation, ResolvedWorldTransform.GetLocation()) > TeleportSnapDistance);
	if (SafeDelta <= 0.0f && !bSnap)
	{
		DesiredLocation += CurrentLookAheadOffset;
		DesiredWorldTransform = FTransform(DesiredRotation, DesiredLocation, GetComponentScale());
		return ResolvedWorldTransform;
	}
	// Desired is the authored/filter input, not the filtered result. Keep it available
	// for diagnostics even when this frame has no time to advance the filter.
	DesiredWorldTransform = FTransform(DesiredRotation, DesiredLocation, GetComponentScale());
	FVector ResolvedLocation = DesiredLocation;
	FQuat ResolvedRotation = DesiredRotation;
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
		const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.0f, Settings.LookAheadDampingSpeed) * SafeDelta);
		CurrentLookAheadOffset = FMath::Lerp(CurrentLookAheadOffset, DesiredLookAhead, FMath::Clamp(Alpha, 0.0f, 1.0f));
	}
	DesiredLocation += CurrentLookAheadOffset;

	if (!bSnap && SafeDelta > 0.0f)
	{
		const float PositionAlpha = 1.0f - FMath::Exp(-FMath::Max(0.0f, Settings.PositionDampingSpeed) * SafeDelta);
		const float RotationAlpha = 1.0f - FMath::Exp(-FMath::Max(0.0f, Settings.RotationDampingSpeed) * SafeDelta);
		if (Settings.PositionDampingSpeed > 0.0f)
		{
			ResolvedLocation = FMath::Lerp(ResolvedWorldTransform.GetLocation(), DesiredLocation, FMath::Clamp(PositionAlpha, 0.0f, 1.0f));
		}
		if (Settings.RotationDampingSpeed > 0.0f)
		{
			ResolvedRotation = FQuat::Slerp(ResolvedWorldTransform.GetRotation(), DesiredRotation, FMath::Clamp(RotationAlpha, 0.0f, 1.0f)).GetNormalized();
		}
	}

	ResolvedWorldTransform = FTransform(ResolvedRotation, ResolvedLocation, GetComponentScale());
	SetWorldLocationAndRotation(ResolvedWorldTransform.GetLocation(), ResolvedWorldTransform.GetRotation(), false, nullptr,
		bSnap ? ETeleportType::TeleportPhysics : ETeleportType::None);
	bInitialized = true;
	bSnapPending = false;
	return ResolvedWorldTransform;
}

void UGKitCameraTrackingComponent::DrawDebugTracking() const
{
	UWorld* World = GetWorld();
	if (!World || !bInitialized) return;

	FTransform SourceTransform;
	FVector SourceVelocity;
	if (ResolveSource(SourceTransform, SourceVelocity))
	{
		(void)SourceVelocity;
		const FVector SourceLocation = SourceTransform.GetLocation();
		const FVector AxisOffset = SourceTransform.GetUnitAxis(EAxis::Z) * 2.0f;
		DrawDebugPoint(World, SourceLocation, 6.0f, FColor::Yellow, false, 0.0f);
		DrawDebugDirectionalArrow(World, SourceLocation + AxisOffset,
			SourceLocation + AxisOffset + SourceTransform.GetUnitAxis(EAxis::X) * TrackingDebugAxisLength,
			4.0f, FColor::Yellow, false, 0.0f, 0, 1.0f);
	}

	const FVector DesiredLocation = DesiredWorldTransform.GetLocation();
	const FVector ResolvedLocation = ResolvedWorldTransform.GetLocation();
	const FVector DesiredAxisOffset = DesiredWorldTransform.GetUnitAxis(EAxis::Z) * 4.0f;
	const FVector ResolvedAxisOffset = ResolvedWorldTransform.GetUnitAxis(EAxis::Z) * 6.0f;
	DrawDebugPoint(World, DesiredLocation, 6.0f, FColor(255, 128, 0), false, 0.0f);
	DrawDebugPoint(World, ResolvedLocation, 7.0f, FColor::Green, false, 0.0f);
	DrawDebugDirectionalArrow(World, DesiredLocation + DesiredAxisOffset,
		DesiredLocation + DesiredAxisOffset + DesiredWorldTransform.GetUnitAxis(EAxis::X) * TrackingDebugAxisLength,
		4.0f, FColor(255, 128, 0), false, 0.0f, 0, 1.0f);
	DrawDebugDirectionalArrow(World, ResolvedLocation + ResolvedAxisOffset,
		ResolvedLocation + ResolvedAxisOffset + ResolvedWorldTransform.GetUnitAxis(EAxis::X) * TrackingDebugAxisLength,
		4.0f, FColor::Green, false, 0.0f, 0, 1.0f);
	if (!DesiredLocation.Equals(ResolvedLocation, 0.5f))
	{
		const FVector Gap = DesiredLocation - ResolvedLocation;
		const float GapDistance = Gap.Size();
		if (GapDistance > TrackingDebugLongLineStart)
		{
			const FVector GapDirection = Gap.GetSafeNormal();
			const FVector DisplayStart = ResolvedLocation + GapDirection * TrackingDebugLongLineStart + FVector::UpVector * 8.0f;
			const FVector DisplayEnd = DisplayStart + GapDirection
				* FMath::Min(GapDistance - TrackingDebugLongLineStart, TrackingDebugLongLineMaxLength);
			DrawDebugLine(World, DisplayStart, DisplayEnd, FColor::Red, false, 0.0f, 0, 0.0f);
			DrawDebugString(World, DisplayEnd, FString::Printf(TEXT("Gap %.0f cm"), GapDistance),
				nullptr, FColor::Red, 0.0f, true);
		}
	}
	const float AngularGapDegrees = FMath::RadiansToDegrees(DesiredWorldTransform.GetRotation().AngularDistance(ResolvedWorldTransform.GetRotation()));
	if (AngularGapDegrees > 0.1f)
	{
		const FVector Midpoint = (DesiredLocation + ResolvedLocation) * 0.5f;
		DrawDebugString(World, Midpoint, FString::Printf(TEXT("Rotation gap: %.1f deg"), AngularGapDegrees), nullptr,
			FColor::Red, 0.0f, true);
	}
}
