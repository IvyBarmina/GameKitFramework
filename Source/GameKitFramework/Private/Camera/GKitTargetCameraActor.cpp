#include "Camera/GKitTargetCameraActor.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Curves/RichCurve.h"

UGKitTargetCameraSpringArmComponent::UGKitTargetCameraSpringArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	bUsePawnControlRotation = false;
	bEnableCameraLag = true;
	bEnableCameraRotationLag = true;
	bUseCameraLagSubstepping = true;
	TargetArmLength = 900.0f;
}

void UGKitTargetCameraSpringArmComponent::UpdateCameraArm(
	const float DeltaTime,
	const bool bSnap,
	const float DesiredArmLength)
{
	TargetArmLength = bSnap
		? DesiredArmLength
		: FMath::FInterpTo(TargetArmLength, DesiredArmLength, FMath::Max(0.0f, DeltaTime), ZoomInterpolationSpeed);
	UpdateDesiredArmLocation(
		false,
		!bSnap && bEnableCameraLag,
		!bSnap && bEnableCameraRotationLag,
		bSnap ? 0.0f : FMath::Max(0.0f, DeltaTime));
}

AGKitTargetCameraActor::AGKitTargetCameraActor(const FObjectInitializer& ObjectInitializer)
	: AActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	if (FRichCurve* ZoomCurve = LookAheadByZoomCurve.GetRichCurve())
	{
		if (ZoomCurve->GetNumKeys() == 0)
		{
			const FKeyHandle NearZoomKey = ZoomCurve->AddKey(0.0f, 0.0f);
			const FKeyHandle FarZoomKey = ZoomCurve->AddKey(1.0f, 1.0f);
			ZoomCurve->SetKeyInterpMode(NearZoomKey, ERichCurveInterpMode::RCIM_Linear);
			ZoomCurve->SetKeyInterpMode(FarZoomKey, ERichCurveInterpMode::RCIM_Linear);
		}
	}
}

void AGKitTargetCameraActor::BeginPlay()
{
	Super::BeginPlay();
	if (HasValidTarget())
	{
		SnapToTarget();
	}
}

void AGKitTargetCameraActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// The Boom and CameraComponent, and their attachment, are authored in each camera BP.
	CameraBoom = FindComponentByClass<UGKitTargetCameraSpringArmComponent>();
	AuthoredCameraComponent = FindComponentByClass<UCameraComponent>();
	if (CameraBoom)
	{
		CameraBoom->PrimaryComponentTick.bCanEverTick = false;
		DesiredArmLength = CameraBoom->TargetArmLength;
	}
	OrbitRotation = GetActorRotation();
	BaseYaw = OrbitRotation.Yaw;
	OrbitRotation.Pitch = FMath::Clamp(
		OrbitRotation.Pitch,
		FMath::Min(MinimumPitch, MaximumPitch),
		FMath::Max(MinimumPitch, MaximumPitch));
	SetActorRotation(OrbitRotation);
}

void AGKitTargetCameraActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTarget();
	TargetActor.Reset();
	Super::EndPlay(EndPlayReason);
}

void AGKitTargetCameraActor::SetTarget(AActor* NewTarget, const bool bSnap)
{
	if (!IsValid(NewTarget) || NewTarget == this || NewTarget->GetWorld() != GetWorld())
	{
		UnbindTarget();
		TargetActor.Reset();
		bHasStaticPivot = false;
		CurrentLookAheadOffset = FVector::ZeroVector;
		LookAheadStopStartOffset = FVector::ZeroVector;
		LookAheadStopElapsed = 0.0f;
		bReturningLookAheadToTarget = false;
		return;
	}

	if (TargetActor.Get() == NewTarget)
	{
		if (bSnap)
		{
			SnapToTarget();
		}
		return;
	}

	UnbindTarget();
	CurrentLookAheadOffset = FVector::ZeroVector;
	LookAheadStopStartOffset = FVector::ZeroVector;
	LookAheadStopElapsed = 0.0f;
	bReturningLookAheadToTarget = false;
	TargetActor = NewTarget;
	bHasStaticPivot = false;
	NewTarget->OnEndPlay.AddDynamic(this, &AGKitTargetCameraActor::HandleTargetEndPlay);

	if (USceneComponent* TargetRoot = NewTarget->GetRootComponent())
	{
		BoundTargetRoot = TargetRoot;
		TargetTransformUpdatedHandle = TargetRoot->TransformUpdated.AddUObject(this, &AGKitTargetCameraActor::HandleTargetTransformUpdated);
	}

	if (bSnap)
	{
		SnapToTarget();
	}
}

AActor* AGKitTargetCameraActor::GetTarget() const
{
	return HasValidTarget() ? TargetActor.Get() : nullptr;
}

void AGKitTargetCameraActor::SetTargetFromAuthoredCamera(AActor* NewTarget)
{
	if (!IsValid(NewTarget) || NewTarget->GetWorld() != GetWorld() || !IsValid(AuthoredCameraComponent) || !IsValid(CameraBoom))
	{
		SetTarget(nullptr, false);
		return;
	}

	const FVector AuthoredCameraLocation = AuthoredCameraComponent->GetComponentLocation();
	const FRotator AuthoredRotation = GetActorRotation();
	SetTarget(NewTarget, false);
	if (!HasValidTarget())
	{
		return;
	}

	OrbitRotation = AuthoredRotation;
	OrbitRotation.Pitch = FMath::Clamp(
		OrbitRotation.Pitch,
		FMath::Min(MinimumPitch, MaximumPitch),
		FMath::Max(MinimumPitch, MaximumPitch));
	OrbitRotation.Roll = 0.0f;
	BaseYaw = OrbitRotation.Yaw;
	YawOffset = 0.0f;
	SetActorRotation(OrbitRotation);

	// Rebase around the new pivot without moving the current camera POV. This is runtime
	// compensation only; the placed Blueprint's authored boom values remain its baseline.
	const FQuat BoomWorldRotation = CameraBoom->GetComponentQuat();
	const FVector WorldArmOrigin = NewTarget->GetActorLocation()
		+ OrbitRotation.RotateVector(CameraBoom->GetRelativeLocation())
		+ CameraBoom->TargetOffset;
	const FVector WorldArmEndWithoutSocket = WorldArmOrigin
		- BoomWorldRotation.GetForwardVector() * DesiredArmLength
		+ BoomWorldRotation.RotateVector(AuthoredCameraComponent->GetRelativeLocation());
	CameraBoom->SocketOffset = BoomWorldRotation.UnrotateVector(AuthoredCameraLocation - WorldArmEndWithoutSocket);
	SnapToTarget();
}

void AGKitTargetCameraActor::SetOrbitPivotLocation(const FVector& WorldLocation)
{
	if (WorldLocation.ContainsNaN())
	{
		SetTarget(nullptr, false);
		return;
	}
	UnbindTarget();
	TargetActor.Reset();
	StaticPivotLocation = WorldLocation;
	bHasStaticPivot = true;
	CurrentLookAheadOffset = FVector::ZeroVector;
	LookAheadStopStartOffset = FVector::ZeroVector;
	LookAheadStopElapsed = 0.0f;
	bReturningLookAheadToTarget = false;
	SnapToTarget();
}

void AGKitTargetCameraActor::SetZoomDistance(const float ArmLength)
{
	if (!FMath::IsFinite(ArmLength) || !CameraBoom) return;
	const float MinLength = FMath::Min(MinimumArmLength, MaximumArmLength);
	const float MaxLength = FMath::Max(MinimumArmLength, MaximumArmLength);
	DesiredArmLength = FMath::Clamp(ArmLength, MinLength, MaxLength);
	CameraBoom->TargetArmLength = DesiredArmLength;
	CameraBoom->UpdateCameraArm(0.0f, true, DesiredArmLength);
	bSnapPending = true;
}

void AGKitTargetCameraActor::CopyRuntimeCameraSetupFrom(const AGKitTargetCameraActor* Source)
{
	if (!IsValid(Source) || Source == this || !CameraBoom || !AuthoredCameraComponent
		|| !Source->CameraBoom || !Source->AuthoredCameraComponent
		|| Source->GetClass() != GetClass())
	{
		return;
	}

	SetActorTransform(Source->GetActorTransform(), false, nullptr, ETeleportType::TeleportPhysics);
	OrbitRotation = Source->OrbitRotation;
	BaseYaw = Source->BaseYaw;
	YawOffset = Source->YawOffset;
	DesiredArmLength = Source->DesiredArmLength;

	CameraBoom->SetRelativeTransform(Source->CameraBoom->GetRelativeTransform());
	CameraBoom->TargetArmLength = Source->CameraBoom->TargetArmLength;
	CameraBoom->SocketOffset = Source->CameraBoom->SocketOffset;
	CameraBoom->TargetOffset = Source->CameraBoom->TargetOffset;
	CameraBoom->bDoCollisionTest = Source->CameraBoom->bDoCollisionTest;
	CameraBoom->ProbeChannel = Source->CameraBoom->ProbeChannel;
	CameraBoom->ProbeSize = Source->CameraBoom->ProbeSize;
	CameraBoom->bEnableCameraLag = Source->CameraBoom->bEnableCameraLag;
	CameraBoom->CameraLagSpeed = Source->CameraBoom->CameraLagSpeed;
	CameraBoom->CameraLagMaxDistance = Source->CameraBoom->CameraLagMaxDistance;
	CameraBoom->bEnableCameraRotationLag = Source->CameraBoom->bEnableCameraRotationLag;
	CameraBoom->CameraRotationLagSpeed = Source->CameraBoom->CameraRotationLagSpeed;
	if (UGKitTargetCameraSpringArmComponent* SourceBoom = Cast<UGKitTargetCameraSpringArmComponent>(Source->CameraBoom))
	{
		if (UGKitTargetCameraSpringArmComponent* TargetBoom = Cast<UGKitTargetCameraSpringArmComponent>(CameraBoom))
		{
			TargetBoom->ZoomInterpolationSpeed = SourceBoom->ZoomInterpolationSpeed;
		}
	}

	AuthoredCameraComponent->SetRelativeTransform(Source->AuthoredCameraComponent->GetRelativeTransform());
	AuthoredCameraComponent->ProjectionMode = Source->AuthoredCameraComponent->ProjectionMode;
	AuthoredCameraComponent->FieldOfView = Source->AuthoredCameraComponent->FieldOfView;
	AuthoredCameraComponent->OrthoWidth = Source->AuthoredCameraComponent->OrthoWidth;
	AuthoredCameraComponent->AspectRatio = Source->AuthoredCameraComponent->AspectRatio;
	AuthoredCameraComponent->bConstrainAspectRatio = Source->AuthoredCameraComponent->bConstrainAspectRatio;
	AuthoredCameraComponent->PostProcessSettings = Source->AuthoredCameraComponent->PostProcessSettings;
	AuthoredCameraComponent->PostProcessBlendWeight = Source->AuthoredCameraComponent->PostProcessBlendWeight;
	InitialCameraRotation = Source->InitialCameraRotation;
	bSnapPending = true;
}

void AGKitTargetCameraActor::SetOrbitPivotToCurrentLocation()
{
	UnbindTarget();
	TargetActor.Reset();
	StaticPivotLocation = GetActorLocation();
	bHasStaticPivot = true;
	CurrentLookAheadOffset = FVector::ZeroVector;
	LookAheadStopStartOffset = FVector::ZeroVector;
	LookAheadStopElapsed = 0.0f;
	bReturningLookAheadToTarget = false;
	SnapToTarget();
}

bool AGKitTargetCameraActor::HasValidTarget() const
{
	const AActor* Target = TargetActor.Get();
	const bool bValidActorTarget = IsValid(Target) && Target != this && Target->GetWorld() == GetWorld();
	return (bValidActorTarget || bHasStaticPivot) && IsValid(CameraBoom) && IsValid(AuthoredCameraComponent);
}

void AGKitTargetCameraActor::AddOrbitInput(const FVector2D Input)
{
	if (!HasValidTarget() || Input.ContainsNaN())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const float DeltaSeconds = World ? FMath::Max(0.0f, World->GetDeltaSeconds()) : 0.0f;
	if (DeltaSeconds <= 0.0f)
	{
		return;
	}

	const float MinYaw = FMath::Min(MinimumYawOffset, MaximumYawOffset);
	const float MaxYaw = FMath::Max(MinimumYawOffset, MaximumYawOffset);
	const float MinPitch = FMath::Min(MinimumPitch, MaximumPitch);
	const float MaxPitch = FMath::Max(MinimumPitch, MaximumPitch);

	YawOffset = FMath::Clamp(YawOffset - Input.X * YawDegreesPerSecond * DeltaSeconds, MinYaw, MaxYaw);
	OrbitRotation.Yaw = BaseYaw + YawOffset;
	OrbitRotation.Pitch = FMath::Clamp(
		OrbitRotation.Pitch - Input.Y * PitchDegreesPerSecond * DeltaSeconds,
		MinPitch,
		MaxPitch);
	OrbitRotation.Roll = 0.0f;
	bSnapPending = false;
}

void AGKitTargetCameraActor::AddZoomInput(const float Input)
{
	if (!HasValidTarget() || FMath::IsNearlyZero(Input) || !FMath::IsFinite(Input) || !CameraBoom)
	{
		return;
	}

	const float MinLength = FMath::Min(MinimumArmLength, MaximumArmLength);
	const float MaxLength = FMath::Max(MinimumArmLength, MaximumArmLength);
	DesiredArmLength = FMath::Clamp(
		DesiredArmLength - Input * ZoomUnitsPerInput,
		MinLength,
		MaxLength);
}

void AGKitTargetCameraActor::SnapToTarget()
{
	bSnapPending = true;
	CurrentLookAheadOffset = FVector::ZeroVector;
	LookAheadStopStartOffset = FVector::ZeroVector;
	LookAheadStopElapsed = 0.0f;
	bReturningLookAheadToTarget = false;
	if (HasValidTarget())
	{
		UpdateCameraSource(0.0f);
	}
}

void AGKitTargetCameraActor::UpdateCameraSource(const float DeltaTime)
{
	if (!HasValidTarget() || !CameraBoom)
	{
		// Keep the last valid transform; callers can reject this source through HasValidTarget().
		return;
	}

	const uint64 CurrentFrame = GFrameCounter;
	if (CurrentFrame == LastPreparedFrame && !bSnapPending)
	{
		return;
	}
	LastPreparedFrame = CurrentFrame;

	AActor* Target = TargetActor.Get();
	FVector DesiredLookAhead = FVector::ZeroVector;
	if (IsValid(Target) && VelocityLookAheadSeconds > 0.0f && MaximumLookAheadDistance > 0.0f)
	{
		const float MinArmLength = FMath::Min(MinimumArmLength, MaximumArmLength);
		const float MaxArmLength = FMath::Max(MinimumArmLength, MaximumArmLength);
		const float NormalizedZoom = MaxArmLength > MinArmLength
			? FMath::Clamp((CameraBoom->TargetArmLength - MinArmLength) / (MaxArmLength - MinArmLength), 0.0f, 1.0f)
			: 0.0f;
		const FRichCurve* ZoomCurve = LookAheadByZoomCurve.GetRichCurveConst();
		const float ZoomLookAheadScale = ZoomCurve && ZoomCurve->GetNumKeys() > 0
			? FMath::Clamp(ZoomCurve->Eval(NormalizedZoom, NormalizedZoom), 0.0f, 1.0f)
			: NormalizedZoom;
		const float ZoomAdjustedMaximum = MaximumLookAheadDistance * ZoomLookAheadScale;
		DesiredLookAhead = (Target->GetVelocity() * VelocityLookAheadSeconds).GetClampedToMaxSize(ZoomAdjustedMaximum);
		if (DesiredLookAhead.ContainsNaN())
		{
			DesiredLookAhead = FVector::ZeroVector;
		}
	}
	const bool bSnap = bSnapPending || DeltaTime <= 0.0f;
	if (bSnap)
	{
		CurrentLookAheadOffset = DesiredLookAhead;
		LookAheadStopElapsed = 0.0f;
		bReturningLookAheadToTarget = false;
	}
	else if (DesiredLookAhead.IsNearlyZero(1.0f))
	{
		if (!bReturningLookAheadToTarget && !CurrentLookAheadOffset.IsNearlyZero())
		{
			LookAheadStopStartOffset = CurrentLookAheadOffset;
			LookAheadStopElapsed = 0.0f;
			bReturningLookAheadToTarget = true;
		}

		if (bReturningLookAheadToTarget)
		{
			LookAheadStopElapsed += DeltaTime;
			const float StopProgress = LookAheadStopDuration > 0.0f
				? FMath::Clamp(LookAheadStopElapsed / LookAheadStopDuration, 0.0f, 1.0f)
				: 1.0f;
			const FRichCurve* StopCurve = LookAheadStopCurve.GetRichCurveConst();
			const float EasedProgress = StopCurve && StopCurve->GetNumKeys() > 0
				? FMath::Clamp(StopCurve->Eval(StopProgress, FMath::SmoothStep(0.0f, 1.0f, StopProgress)), 0.0f, 1.0f)
				: FMath::SmoothStep(0.0f, 1.0f, StopProgress);
			CurrentLookAheadOffset = FMath::Lerp(LookAheadStopStartOffset, FVector::ZeroVector, EasedProgress);
			if (StopProgress >= 1.0f)
			{
				CurrentLookAheadOffset = FVector::ZeroVector;
				bReturningLookAheadToTarget = false;
			}
		}
	}
	else
	{
		bReturningLookAheadToTarget = false;
		LookAheadStopElapsed = 0.0f;
		CurrentLookAheadOffset = LookAheadLagSpeed > 0.0f
			? FMath::VInterpTo(CurrentLookAheadOffset, DesiredLookAhead, DeltaTime, LookAheadLagSpeed)
			: DesiredLookAhead;
	}
	// Keep the camera anchored to the actor. Only the optional velocity look-ahead is damped,
	// so direction changes cannot make the base pivot trail far behind the followed Pawn.
	const FVector TargetLocation = IsValid(Target) ? Target->GetActorLocation() : StaticPivotLocation;
	const FVector PivotLocation = TargetLocation + CurrentLookAheadOffset;
	#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (CameraBoom->bDrawDebugLagMarkers)
	{
		const FVector DesiredPivotLocation = TargetLocation + DesiredLookAhead;
		UWorld* World = GetWorld();
		DrawDebugSphere(World, TargetLocation, 7.0f, 8, FColor::Green);
		DrawDebugSphere(World, DesiredPivotLocation, 7.0f, 8, FColor::Yellow);
		DrawDebugSphere(World, PivotLocation, 5.0f, 8, FColor::Cyan);
		DrawDebugLine(World, TargetLocation, DesiredPivotLocation, FColor::Yellow, false, 0.0f, 0, 1.5f);
		DrawDebugLine(World, DesiredPivotLocation, PivotLocation, FColor::Cyan, false, 0.0f, 0, 1.5f);
	}
	#endif

	SetActorLocationAndRotation(PivotLocation, OrbitRotation, false, nullptr, ETeleportType::TeleportPhysics);
	CameraBoom->UpdateCameraArm(DeltaTime, bSnap, DesiredArmLength);
	bSnapPending = false;
}

void AGKitTargetCameraActor::CalcCamera(const float DeltaTime, FMinimalViewInfo& OutResult)
{
	UpdateCameraSource(DeltaTime);
	if (IsValid(AuthoredCameraComponent))
	{
		AuthoredCameraComponent->GetCameraView(DeltaTime, OutResult);
		return;
	}
	Super::CalcCamera(DeltaTime, OutResult);
}

void AGKitTargetCameraActor::UnbindTarget()
{
	if (AActor* Target = TargetActor.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &AGKitTargetCameraActor::HandleTargetEndPlay);
	}

	if (USceneComponent* TargetRoot = BoundTargetRoot.Get())
	{
		TargetRoot->TransformUpdated.Remove(TargetTransformUpdatedHandle);
	}
	TargetTransformUpdatedHandle.Reset();
	BoundTargetRoot.Reset();
}

void AGKitTargetCameraActor::HandleTargetTransformUpdated(
	USceneComponent* UpdatedComponent,
	const EUpdateTransformFlags UpdateTransformFlags,
	const ETeleportType Teleport)
{
	if (UpdatedComponent == BoundTargetRoot.Get()
		&& Teleport == ETeleportType::TeleportPhysics)
	{
		SnapToTarget();
	}
}

void AGKitTargetCameraActor::HandleTargetEndPlay(AActor* Actor, const EEndPlayReason::Type EndPlayReason)
{
	if (Actor == TargetActor.Get())
	{
		UnbindTarget();
		TargetActor.Reset();
		bHasStaticPivot = false;
	}
}

