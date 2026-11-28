#include "Camera/GKitSpringArmComponent.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraSpringArm, Log, All);

UGKitSpringArmComponent::UGKitSpringArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bEnableCameraLag = false;
	bEnableCameraRotationLag = false;
	bUseCameraLagSubstepping = false;
	TargetArmLength = 500.0f;
}

void UGKitSpringArmComponent::BeginPlay()
{
	Super::BeginPlay();
	bool bEvaluatedByOperator = false;
	if (AActor* Owner = GetOwner())
	{
		TArray<UGKitCameraOperatorComponent*> Operators;
		Owner->GetComponents<UGKitCameraOperatorComponent>(Operators);
		for (UGKitCameraOperatorComponent* Operator : Operators)
		{
			if (IsValid(Operator) && Operator->ResolveReferences() && Operator->GetSpringArm() == this)
			{
				Operator->AcquireSpringArmEvaluationOwnership(this);
				bEvaluatedByOperator = true;
				break;
			}
		}
	}
	// An Operator claims and restores this arm's native tick explicitly. An unclaimed arm
	// keeps the native SpringArm update, including Pawn Control Rotation and collision.
	SetComponentTickEnabled(!bEvaluatedByOperator);
}

void UGKitSpringArmComponent::UpdateCameraArm(const float DeltaTime, const bool bSnap, const float DesiredArmLength)
{
	if ((bEnableCameraLag || bEnableCameraRotationLag) && !bWarnedIgnoredLagSettings)
	{
		bWarnedIgnoredLagSettings = true;
		UE_LOG(LogGKitCameraSpringArm, Warning,
			TEXT("SpringArm lag flags on %s are ignored by GKit evaluation; use the Anchor tracking damping to avoid duplicate filtering."),
			*GetNameSafe(this));
	}
	const float MinimumLength = FMath::Min(MinimumArmLength, MaximumArmLength);
	const float MaximumLength = FMath::Max(MinimumArmLength, MaximumArmLength);
	const float ClampedDesiredLength = FMath::Clamp(DesiredArmLength, MinimumLength, MaximumLength);
	TargetArmLength = bSnap || ZoomInterpolationSpeed <= 0.0f
		? ClampedDesiredLength
		: FMath::FInterpTo(TargetArmLength, ClampedDesiredLength, FMath::Max(0.0f, DeltaTime), ZoomInterpolationSpeed);
	const FVector AuthoredTargetOffset = TargetOffset;
	const FVector AuthoredSocketOffset = SocketOffset;
	if (bUseArmLengthOffsetRange)
	{
		const float MinLength = FMath::Min(MinimumArmLength, MaximumArmLength);
		const float MaxLength = FMath::Max(MinimumArmLength, MaximumArmLength);
		const float Alpha = MaxLength > MinLength
			? FMath::Clamp((TargetArmLength - MinLength) / (MaxLength - MinLength), 0.0f, 1.0f)
			: 1.0f;
		TargetOffset = FMath::Lerp(MinimumTargetOffset, MaximumTargetOffset, Alpha);
		SocketOffset = FMath::Lerp(MinimumSocketOffset, MaximumSocketOffset, Alpha);
	}
	UpdateDesiredArmLocation(
		bDoCollisionTest,
		false,
		false,
		bSnap ? 0.0f : FMath::Max(0.0f, DeltaTime));
	TargetOffset = AuthoredTargetOffset;
	SocketOffset = AuthoredSocketOffset;
}

void UGKitSpringArmComponent::SetCollisionIgnoredActor(AActor* Actor)
{
	AActor* DesiredActor = IsValid(Actor) ? Actor : nullptr;
	if (CollisionIgnoredActor.Get() == DesiredActor && !CollisionIgnoredActor.IsStale()) return;
	CollisionIgnoredActor = DesiredActor;
}

void UGKitSpringArmComponent::DrawDebugArm() const
{
	UWorld* World = GetWorld();
	if (!World) return;

	FVector EffectiveTargetOffset = TargetOffset;
	if (bUseArmLengthOffsetRange)
	{
		const float MinLength = FMath::Min(MinimumArmLength, MaximumArmLength);
		const float MaxLength = FMath::Max(MinimumArmLength, MaximumArmLength);
		const float Alpha = MaxLength > MinLength
			? FMath::Clamp((TargetArmLength - MinLength) / (MaxLength - MinLength), 0.0f, 1.0f)
			: 1.0f;
		EffectiveTargetOffset = FMath::Lerp(MinimumTargetOffset, MaximumTargetOffset, Alpha);
	}

	const FVector Pivot = GetComponentLocation() + GetTargetRotation().RotateVector(EffectiveTargetOffset);
	const FVector UnobstructedCamera = GetUnfixedCameraPosition();
	const FVector ResolvedCamera = GetSocketLocation(USpringArmComponent::SocketName);
	DrawDebugPoint(World, Pivot, 6.0f, FColor::Blue, false, 0.0f);
	DrawDebugPoint(World, UnobstructedCamera, 5.0f, FColor(255, 128, 0), false, 0.0f);
	DrawDebugPoint(World, ResolvedCamera, 6.0f, FColor::Cyan, false, 0.0f);
	const auto DrawCappedConnector = [World](const FVector& Start, const FVector& End,
		const FColor& Color, const float HeightOffset)
	{
		const FVector Delta = End - Start;
		const float Distance = Delta.Size();
		const FVector Offset(0.0f, 0.0f, HeightOffset);
		const FVector DisplayStart = Start + Offset;
		const FVector DisplayEnd = DisplayStart + Delta.GetSafeNormal() * FMath::Min(Distance, 350.0f);
		DrawDebugLine(World, DisplayStart, DisplayEnd, Color, false, 0.0f, 0, 0.0f);
		if (Distance > 350.0f)
			DrawDebugString(World, DisplayEnd, FString::Printf(TEXT("Arm %.0f cm"), Distance), nullptr, Color, 0.0f, true);
	};
	DrawCappedConnector(Pivot, UnobstructedCamera, FColor(255, 128, 0), 2.0f);
	DrawCappedConnector(Pivot, ResolvedCamera, FColor::Cyan, 4.0f);
	if (!UnobstructedCamera.Equals(ResolvedCamera, 1.0f))
	{
		DrawCappedConnector(UnobstructedCamera, ResolvedCamera, FColor::Red, 6.0f);
	}
}

void UGKitSpringArmComponent::UpdateDesiredArmLocation(
	const bool bDoTrace, const bool bDoLocationLag, const bool bDoRotationLag, const float DeltaTime)
{
	AActor* IgnoreActor = CollisionIgnoredActor.Get();
	if (!bDoTrace || !IsValid(IgnoreActor) || FMath::IsNearlyZero(TargetArmLength))
	{
		Super::UpdateDesiredArmLocation(bDoTrace, bDoLocationLag, bDoRotationLag, DeltaTime);
		return;
	}

	Super::UpdateDesiredArmLocation(false, bDoLocationLag, bDoRotationLag, DeltaTime);
	UWorld* World = GetWorld();
	if (!World) return;

	const FVector ArmOrigin = GetComponentLocation() + TargetOffset;
	const FVector DesiredArmLocation = GetUnfixedCameraPosition();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SpringArm), false, GetOwner());
	QueryParams.AddIgnoredActor(IgnoreActor);

	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(
		Hit,
		ArmOrigin,
		DesiredArmLocation,
		FQuat::Identity,
		ProbeChannel,
		FCollisionShape::MakeSphere(FMath::Max(0.0f, ProbeSize)),
		QueryParams);
	if (!bHit || !Hit.bBlockingHit) return;

	const FVector ResultLocation = BlendLocations(DesiredArmLocation, Hit.Location, true, DeltaTime);
	const FTransform WorldCameraTransform(GetSocketRotation(USpringArmComponent::SocketName), ResultLocation);
	const FTransform RelativeCameraTransform = WorldCameraTransform.GetRelativeTransform(GetComponentTransform());
	RelativeSocketLocation = RelativeCameraTransform.GetLocation();
	RelativeSocketRotation = RelativeCameraTransform.GetRotation();
	UnfixedCameraPosition = DesiredArmLocation;
	bIsCameraFixed = true;
	UpdateChildTransforms();
}
