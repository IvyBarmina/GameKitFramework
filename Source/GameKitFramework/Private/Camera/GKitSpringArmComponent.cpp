#include "Camera/GKitSpringArmComponent.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"

UGKitSpringArmComponent::UGKitSpringArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	bUsePawnControlRotation = false;
	bEnableCameraLag = false;
	bEnableCameraRotationLag = true;
	bUseCameraLagSubstepping = true;
	TargetArmLength = 500.0f;
}

void UGKitSpringArmComponent::UpdateCameraArm(const float DeltaTime, const bool bSnap, const float DesiredArmLength)
{
	TargetArmLength = bSnap
		? DesiredArmLength
		: FMath::FInterpTo(TargetArmLength, DesiredArmLength, FMath::Max(0.0f, DeltaTime), ZoomInterpolationSpeed);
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
		!bSnap && bEnableCameraLag,
		!bSnap && bEnableCameraRotationLag,
		bSnap ? 0.0f : FMath::Max(0.0f, DeltaTime));
	TargetOffset = AuthoredTargetOffset;
	SocketOffset = AuthoredSocketOffset;
}

void UGKitSpringArmComponent::SetCollisionIgnoredActor(AActor* Actor)
{
	CollisionIgnoredActor = IsValid(Actor) ? Actor : nullptr;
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
