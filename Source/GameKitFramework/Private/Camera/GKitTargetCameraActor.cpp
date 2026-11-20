#include "Camera/GKitTargetCameraActor.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Curves/RichCurve.h"

UGKitTargetCameraSpringArmComponent::UGKitTargetCameraSpringArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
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
	TArray<UGKitSpringArmComponent*> Booms;
	TArray<UCameraComponent*> Cameras;
	GetComponents(Booms);
	GetComponents(Cameras);
	CameraBoom = Booms.Num() == 1 ? Booms[0] : nullptr;
	AuthoredCameraComponent = Cameras.Num() == 1 ? Cameras[0] : nullptr;
	if (Booms.Num() > 1 || Cameras.Num() > 1)
	{
		UE_LOG(LogTemp, Error, TEXT("%s requires exactly one authored GKit Spring Arm and one camera component (found %d arm(s), %d camera(s))."),
			*GetName(), Booms.Num(), Cameras.Num());
	}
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

void AGKitTargetCameraActor::PrepareCameraSource(float DeltaTime)
{
	// Derived rigs may update authored camera parameters here, before the manager advances the boom.
}

void AGKitTargetCameraActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTarget();
	TargetActor.Reset();
	TargetPivotComponent.Reset();
	Super::EndPlay(EndPlayReason);
}

void AGKitTargetCameraActor::SetTarget(AActor* NewTarget, const bool bSnap)
{
	if (!IsValid(NewTarget) || NewTarget == this || NewTarget->GetWorld() != GetWorld())
	{
		UnbindTarget();
		TargetActor.Reset();
		TargetPivotComponent.Reset();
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
	TargetPivotComponent.Reset();
	CurrentLookAheadOffset = FVector::ZeroVector;
	LookAheadStopStartOffset = FVector::ZeroVector;
	LookAheadStopElapsed = 0.0f;
	bReturningLookAheadToTarget = false;
	TargetActor = NewTarget;
	if (CameraBoom)
	{
		if (UGKitSpringArmComponent* GKitBoom = Cast<UGKitSpringArmComponent>(CameraBoom))
		{
			GKitBoom->SetCollisionIgnoredActor(NewTarget);
		}
	}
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

bool AGKitTargetCameraActor::SetTargetPivotComponent(USceneComponent* PivotComponent)
{
	if (!PivotComponent)
	{
		TargetPivotComponent.Reset();
		bSnapPending = true;
		return true;
	}

	if (!IsValid(PivotComponent) || PivotComponent->GetWorld() != GetWorld()
		|| PivotComponent->GetOwner() != TargetActor.Get())
	{
		return false;
	}

	TargetPivotComponent = PivotComponent;
	bSnapPending = true;
	return true;
}

FVector AGKitTargetCameraActor::GetTargetPivotLocation(const AActor* Target) const
{
	if (const USceneComponent* Pivot = TargetPivotComponent.Get(); IsValid(Pivot) && Pivot->GetOwner() == Target)
	{
		return Pivot->GetComponentLocation();
	}
	return IsValid(Target) ? Target->GetActorTransform().TransformPosition(TargetPivotOffset) : FVector::ZeroVector;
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
	const FVector WorldArmOrigin = GetTargetPivotLocation(NewTarget)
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
	TargetPivotComponent.Reset();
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

void AGKitTargetCameraActor::SetDesiredArmLengthSmooth(const float ArmLength)
{
	if (!FMath::IsFinite(ArmLength) || !CameraBoom) return;
	const float MinLength = FMath::Min(MinimumArmLength, MaximumArmLength);
	const float MaxLength = FMath::Max(MinimumArmLength, MaximumArmLength);
	DesiredArmLength = FMath::Clamp(ArmLength, MinLength, MaxLength);
}

void AGKitTargetCameraActor::SetCameraRotation(const FRotator& Rotation, const bool bSnap)
{
	if (Rotation.ContainsNaN()) return;
	OrbitRotation = Rotation;
	OrbitRotation.Pitch = FMath::Clamp(OrbitRotation.Pitch,
		FMath::Min(MinimumPitch, MaximumPitch), FMath::Max(MinimumPitch, MaximumPitch));
	OrbitRotation.Roll = 0.0f;
	BaseYaw = OrbitRotation.Yaw;
	YawOffset = 0.0f;
	SetActorRotation(OrbitRotation);
	bSnapPending = bSnap;
	if (bSnap) SnapToTarget();
}

void AGKitTargetCameraActor::SetPitchLimits(const float Minimum, const float Maximum)
{
	MinimumPitch = FMath::Clamp(Minimum, -89.0f, 89.0f);
	MaximumPitch = FMath::Clamp(Maximum, -89.0f, 89.0f);
	OrbitRotation.Pitch = FMath::Clamp(OrbitRotation.Pitch,
		FMath::Min(MinimumPitch, MaximumPitch), FMath::Max(MinimumPitch, MaximumPitch));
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
	if (UGKitSpringArmComponent* SourceBoom = Cast<UGKitSpringArmComponent>(Source->CameraBoom))
	{
		if (UGKitSpringArmComponent* TargetBoom = Cast<UGKitSpringArmComponent>(CameraBoom))
		{
			TargetBoom->ZoomInterpolationSpeed = SourceBoom->ZoomInterpolationSpeed;
			TargetBoom->bUseArmLengthOffsetRange = SourceBoom->bUseArmLengthOffsetRange;
			TargetBoom->MinimumTargetOffset = SourceBoom->MinimumTargetOffset;
			TargetBoom->MaximumTargetOffset = SourceBoom->MaximumTargetOffset;
			TargetBoom->MinimumSocketOffset = SourceBoom->MinimumSocketOffset;
			TargetBoom->MaximumSocketOffset = SourceBoom->MaximumSocketOffset;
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
	TargetPivotComponent.Reset();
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
	const FVector TargetLocation = IsValid(Target) ? GetTargetPivotLocation(Target) : StaticPivotLocation;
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
	if (UGKitSpringArmComponent* GKitBoom = Cast<UGKitSpringArmComponent>(CameraBoom))
	{
		GKitBoom->SetCollisionIgnoredActor(nullptr);
	}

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
		TargetPivotComponent.Reset();
		bHasStaticPivot = false;
	}
}

void AGKitThirdPersonCameraActor::SetAiming(const bool bNewAiming, const float BlendSpeed)
{
	SetThirdPersonStance(bNewAiming ? EGKitThirdPersonStance::Aiming : EGKitThirdPersonStance::Lowered, BlendSpeed);
}

AGKitThirdPersonCameraActor::AGKitThirdPersonCameraActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Lowered.ShoulderOffset = FVector::ZeroVector;
	Armed.CameraDistance = 420.0f;
	Armed.ShoulderOffset = FVector(0.0f, 60.0f, 10.0f);
	Armed.FieldOfView = 90.0f;
	Armed.CameraLagSpeed = 14.0f;
	Armed.RotationLagSpeed = 12.0f;
	Aiming.CameraDistance = 220.0f;
	Aiming.ShoulderOffset = FVector(0.0f, 45.0f, 5.0f);
	Aiming.FieldOfView = 75.0f;
	Aiming.CameraLagSpeed = 18.0f;
	Aiming.RotationLagSpeed = 18.0f;
}

const FGKitThirdPersonCameraProfile& AGKitThirdPersonCameraActor::GetProfileForStance(const EGKitThirdPersonStance Stance) const
{
	switch (Stance)
	{
	case EGKitThirdPersonStance::Armed: return Armed;
	case EGKitThirdPersonStance::Aiming: return Aiming;
	case EGKitThirdPersonStance::Lowered:
	default: return Lowered;
	}
}

void AGKitThirdPersonCameraActor::SetThirdPersonStance(const EGKitThirdPersonStance NewStance, const float BlendSpeed)
{
	if (CurrentStance == NewStance)
	{
		if (BlendSpeed >= 0.0f) StanceBlendSpeed = BlendSpeed;
		return;
	}

	if (!bStanceProfileInitialized)
	{
		CurrentProfile = Lowered;
		bStanceProfileInitialized = true;
	}
	TransitionStartProfile = CurrentProfile;
	TargetProfile = GetProfileForStance(NewStance);
	CurrentStance = NewStance;
	StanceBlendAlpha = 0.0f;
	if (BlendSpeed >= 0.0f) StanceBlendSpeed = BlendSpeed;
	if (StanceBlendSpeed <= 0.0f)
	{
		StanceBlendAlpha = 1.0f;
		CurrentProfile = TargetProfile;
	}
}

void AGKitThirdPersonCameraActor::SetShoulderSide(const EGKitCameraShoulderSide Side, const float BlendSpeed)
{
	TargetShoulderSide = Side == EGKitCameraShoulderSide::Right ? 1.0f : -1.0f;
	StanceBlendSpeed = FMath::Max(0.0f, BlendSpeed);
}

void AGKitThirdPersonCameraActor::SnapToCurrentTarget()
{
	TransitionStartProfile = GetProfileForStance(CurrentStance);
	TargetProfile = TransitionStartProfile;
	CurrentProfile = TargetProfile;
	StanceBlendAlpha = 1.0f;
	ShoulderSideBlend = TargetShoulderSide;
	ApplyCurrentStanceProfile();
	Super::SnapToTarget();
}

void AGKitThirdPersonCameraActor::AddOrbitInput(const FVector2D Input)
{
	if (!Input.ContainsNaN() && GetWorld())
	{
		const float DeltaSeconds = FMath::Max(0.0f, GetWorld()->GetDeltaSeconds());
		ApplyLookRotationDelta(-Input.X * 180.0f * DeltaSeconds, -Input.Y * 120.0f * DeltaSeconds);
	}
}

void AGKitThirdPersonCameraActor::ApplyLookRotationDelta(const float YawDelta, const float PitchDelta)
{
	if (!FMath::IsFinite(YawDelta) || !FMath::IsFinite(PitchDelta)) return;
	FRotator Rotation = GetCameraRotation();
	Rotation.Yaw += YawDelta;
	Rotation.Pitch += PitchDelta;
	SetCameraRotation(Rotation, false);
}

void AGKitThirdPersonCameraActor::AddZoomInput(const float Input)
{
	if (!FMath::IsFinite(Input) || FMath::IsNearlyZero(Input)) return;
	ZoomOffset = FMath::Clamp(ZoomOffset - Input * 120.0f, -250.0f, 1200.0f);
}

void AGKitThirdPersonCameraActor::ApplyCurrentStanceProfile()
{
	const float Distance = FMath::Max(50.0f, CurrentProfile.CameraDistance + ZoomOffset);
	FVector Shoulder = CurrentProfile.ShoulderOffset;
	Shoulder.Y *= ShoulderSideBlend;

	if (USpringArmComponent* Boom = GetCameraBoom())
	{
		Boom->SocketOffset = Shoulder;
		Boom->bEnableCameraLag = CurrentProfile.CameraLagSpeed > 0.0f;
		Boom->CameraLagSpeed = CurrentProfile.CameraLagSpeed;
		Boom->bEnableCameraRotationLag = CurrentProfile.RotationLagSpeed > 0.0f;
		Boom->CameraRotationLagSpeed = CurrentProfile.RotationLagSpeed;
		SetDesiredArmLengthSmooth(Distance);
	}
	if (UCameraComponent* Camera = GetAuthoredCameraComponent())
	{
		Camera->FieldOfView = FMath::Clamp(CurrentProfile.FieldOfView, 1.0f, 179.0f);
	}
}

void AGKitThirdPersonCameraActor::PrepareCameraSource(const float DeltaTime)
{
	if (!bStanceProfileInitialized)
	{
		TransitionStartProfile = Lowered;
		TargetProfile = Lowered;
		CurrentProfile = Lowered;
		CurrentStance = EGKitThirdPersonStance::Lowered;
		StanceBlendAlpha = 1.0f;
		bStanceProfileInitialized = true;
	}

	StanceBlendAlpha = StanceBlendSpeed > 0.0f
		? FMath::FInterpTo(StanceBlendAlpha, 1.0f, FMath::Max(0.0f, DeltaTime), StanceBlendSpeed)
		: 1.0f;
	CurrentProfile.CameraDistance = FMath::Lerp(TransitionStartProfile.CameraDistance, TargetProfile.CameraDistance, StanceBlendAlpha);
	CurrentProfile.ShoulderOffset = FMath::Lerp(TransitionStartProfile.ShoulderOffset, TargetProfile.ShoulderOffset, StanceBlendAlpha);
	CurrentProfile.FieldOfView = FMath::Lerp(TransitionStartProfile.FieldOfView, TargetProfile.FieldOfView, StanceBlendAlpha);
	CurrentProfile.CameraLagSpeed = FMath::Lerp(TransitionStartProfile.CameraLagSpeed, TargetProfile.CameraLagSpeed, StanceBlendAlpha);
	CurrentProfile.RotationLagSpeed = FMath::Lerp(TransitionStartProfile.RotationLagSpeed, TargetProfile.RotationLagSpeed, StanceBlendAlpha);
	ShoulderSideBlend = StanceBlendSpeed > 0.0f
		? FMath::FInterpTo(ShoulderSideBlend, TargetShoulderSide, FMath::Max(0.0f, DeltaTime), StanceBlendSpeed)
		: TargetShoulderSide;
	ApplyCurrentStanceProfile();
}

void AGKitThirdPersonCameraActor::CalcCamera(const float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
}

void AGKitThirdPersonCameraActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SetPitchLimits(ThirdPersonMinimumPitch, ThirdPersonMaximumPitch);
	ZoomOffset = 0.0f;
	CurrentStance = EGKitThirdPersonStance::Lowered;
	TransitionStartProfile = Lowered;
	TargetProfile = Lowered;
	CurrentProfile = Lowered;
	StanceBlendAlpha = 1.0f;
	ShoulderSideBlend = TargetShoulderSide;
	bStanceProfileInitialized = true;
	if (!GetCameraBoom() || !GetAuthoredCameraComponent())
	{
		UE_LOG(LogTemp, Error, TEXT("%s requires one Blueprint-authored UGKitSpringArmComponent and one UCameraComponent."), *GetName());
		return;
	}
	SetZoomDistance(FMath::Max(50.0f, Lowered.CameraDistance));
	ApplyCurrentStanceProfile();
}

