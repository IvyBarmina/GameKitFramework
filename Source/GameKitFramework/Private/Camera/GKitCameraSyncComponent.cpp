#include "Camera/GKitCameraSyncComponent.h"

#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitTargetCameraActor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraSync, Log, All);

UGKitCameraSyncComponent::UGKitCameraSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UGKitCameraSyncComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AGKitCameraDirector* Director = BoundDirector.Get())
	{
		HandleCameraControlPolicyChanged(Director->GetCameraControlPolicy(), Director->GetCameraControlViewRotation());
	}
}

void UGKitCameraSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindCameraDirector(BoundDirector.Get());
	Super::EndPlay(EndPlayReason);
}

void UGKitCameraSyncComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AGKitCameraDirector* Director = BoundDirector.Get();
	if (!IsValid(Director)) return;

	FGKitCameraPawnRotationPolicy Policy;
	if (!Director->GetActivePawnRotationPolicy(Policy))
	{
		if (bRotationPolicyActive) ApplyPawnRotationPolicy(ActiveRotationPolicy, ActiveRotationInterpolationSpeed,
			Director->GetCameraControlViewRotation(), false);
		return;
	}
	const float InterpolationSpeed = Director->GetActivePawnRotationInterpolationSpeed();

	if (!bRotationPolicyActive || Policy.ID != ActiveRotationPolicy.ID
		|| Policy.bUseControllerRotationYaw != ActiveRotationPolicy.bUseControllerRotationYaw
		|| Policy.bOrientRotationToMovement != ActiveRotationPolicy.bOrientRotationToMovement
		|| Policy.bUseControllerDesiredRotation != ActiveRotationPolicy.bUseControllerDesiredRotation
		|| !FMath::IsNearlyEqual(InterpolationSpeed, ActiveRotationInterpolationSpeed))
	{
		ApplyPawnRotationPolicy(Policy, InterpolationSpeed, Director->GetCameraControlViewRotation(), true);
	}

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = BoundCharacterMovement.Get();
	if (!IsValid(Character) || !IsValid(Movement) || !bRotationPolicyActive) return;

	// Let CharacterMovement remain the rotation owner. The active Mode's interpolation
	// speed scales its yaw rate only for policies that delegate orientation to it.
	if (!ActiveRotationPolicy.bOrientRotationToMovement && !ActiveRotationPolicy.bUseControllerDesiredRotation)
	{
		Movement->RotationRate.Yaw = OriginalCharacterRotationRateYaw;
		return;
	}
	if (ActiveRotationInterpolationSpeed <= 0.0f)
	{
		Movement->RotationRate.Yaw = 36000.0f;
		return;
	}

	float TargetYaw = Character->GetActorRotation().Yaw;
	bool bHasTargetYaw = false;
	if (ActiveRotationPolicy.bUseControllerDesiredRotation)
	{
		const FRotator CameraRotation = Director->GetCameraControlViewRotation();
		if (!CameraRotation.ContainsNaN())
		{
			TargetYaw = CameraRotation.Yaw;
			bHasTargetYaw = true;
		}
	}
	else if (ActiveRotationPolicy.bOrientRotationToMovement)
	{
		const FVector PlanarVelocity = Character->GetVelocity().GetSafeNormal2D();
		if (!PlanarVelocity.IsNearlyZero())
		{
			TargetYaw = PlanarVelocity.Rotation().Yaw;
			bHasTargetYaw = true;
		}
	}

	if (bHasTargetYaw)
	{
		const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, TargetYaw));
		Movement->RotationRate.Yaw = FMath::Clamp(YawError * ActiveRotationInterpolationSpeed, 0.0f, 36000.0f);
	}
	else
	{
		Movement->RotationRate.Yaw = 0.0f;
	}
}

void UGKitCameraSyncComponent::BindCameraDirector(AGKitCameraDirector* Director)
{
	if (!IsValid(Director) || Director == BoundDirector.Get())
	{
		if (IsValid(Director)) HandleCameraControlPolicyChanged(Director->GetCameraControlPolicy(), Director->GetCameraControlViewRotation());
		return;
	}
	UnbindCameraDirector(BoundDirector.Get());
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!IsValid(Pawn))
	{
		UE_LOG(LogGKitCameraSync, Warning, TEXT("%s is not attached to a Pawn; camera synchronization was not bound."), *GetNameSafe(GetOwner()));
		return;
	}
	BoundDirector = Director;
	BoundController = Pawn->GetController();
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			BoundCharacterMovement = Movement;
			bOriginalUseControllerRotationYaw = Character->bUseControllerRotationYaw;
			bOriginalOrientRotationToMovement = Movement->bOrientRotationToMovement;
			bOriginalUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
			OriginalCharacterRotationRateYaw = Movement->RotationRate.Yaw;
			bCapturedCharacterMovementSettings = true;
		}
	}
	Director->OnCameraControlPolicyChanged.AddUniqueDynamic(this, &ThisClass::HandleCameraControlPolicyChanged);
	HandleCameraControlPolicyChanged(Director->GetCameraControlPolicy(), Director->GetCameraControlViewRotation());
}

void UGKitCameraSyncComponent::UnbindCameraDirector(AGKitCameraDirector* Director)
{
	AGKitCameraDirector* Bound = BoundDirector.Get();
	if (IsValid(Director) && Director != Bound) return;
	if (IsValid(Bound)) Bound->OnCameraControlPolicyChanged.RemoveDynamic(this, &ThisClass::HandleCameraControlPolicyChanged);
	RestoreCharacterMovementSettings(true);
	BoundDirector.Reset();
	BoundController.Reset();
}

const FGKitPawnCameraContextOverride* UGKitCameraSyncComponent::FindContextOverride(
	UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const
{
	bOutAmbiguous = false;
	if (!IsValid(Context)) return nullptr;

	const FGKitPawnCameraContextOverride* Match = nullptr;
	for (const FGKitPawnCameraContextOverride& Override : ContextOverrides)
	{
		if (Override.Context != Context) continue;
		if (Match)
		{
			bOutAmbiguous = true;
			return nullptr;
		}
		Match = &Override;
	}
	return Match;
}

void UGKitCameraSyncComponent::HandleCameraControlPolicyChanged(
	const EGKitCameraControlPolicy Policy, const FRotator ViewRotation)
{
	AGKitCameraDirector* Director = BoundDirector.Get();
	ApplyCameraControlPolicy(Policy, ViewRotation, IsValid(Director) && Director->HasActiveCameraControlPolicy());
}

void UGKitCameraSyncComponent::ApplyCameraControlPolicy(
	const EGKitCameraControlPolicy Policy, const FRotator ViewRotation, const bool bPolicyActive)
{
	AGKitCameraDirector* Director = BoundDirector.Get();
	FGKitCameraPawnRotationPolicy RotationPolicy;
	const bool bHasDetailedPolicy = IsValid(Director) && Director->GetActivePawnRotationPolicy(RotationPolicy);
	if (bHasDetailedPolicy)
	{
		ApplyPawnRotationPolicy(RotationPolicy, Director->GetActivePawnRotationInterpolationSpeed(), ViewRotation, bPolicyActive);
		return;
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()); IsValid(Character) && bCapturedCharacterMovementSettings)
	{
		UCharacterMovementComponent* Movement = BoundCharacterMovement.Get();
		if (!bPolicyActive) RestoreCharacterMovementSettings();
		else if (IsValid(Movement))
		{
			Character->bUseControllerRotationYaw = false;
			Movement->bOrientRotationToMovement = bOriginalOrientRotationToMovement;
			Movement->bUseControllerDesiredRotation = false;
		}
	}
	OnPawnCameraControlPolicyChanged(Policy, ViewRotation, bPolicyActive);
}

void UGKitCameraSyncComponent::ApplyPawnRotationPolicy(
	const FGKitCameraPawnRotationPolicy& Policy, const float InterpolationSpeed,
	const FRotator ViewRotation, const bool bPolicyActive)
{
	bRotationPolicyActive = bPolicyActive;
	if (bPolicyActive)
	{
		ActiveRotationPolicy = Policy;
		ActiveRotationInterpolationSpeed = FMath::Max(0.0f, InterpolationSpeed);
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()); IsValid(Character) && bCapturedCharacterMovementSettings)
	{
		UCharacterMovementComponent* Movement = BoundCharacterMovement.Get();
		if (!bPolicyActive)
		{
			RestoreCharacterMovementSettings();
		}
		else if (IsValid(Movement))
		{
			Character->bUseControllerRotationYaw = Policy.bUseControllerRotationYaw;
			Movement->bUseControllerDesiredRotation = Policy.bUseControllerDesiredRotation;
			Movement->bOrientRotationToMovement = Policy.bOrientRotationToMovement;
		}
	}
	const EGKitCameraControlPolicy LegacyPolicy =
		(Policy.bUseControllerRotationYaw || Policy.bUseControllerDesiredRotation)
			? EGKitCameraControlPolicy::CameraFacing
			: Policy.bOrientRotationToMovement
				? EGKitCameraControlPolicy::MovementOriented
				: EGKitCameraControlPolicy::FreeLook;
	OnPawnCameraControlPolicyChanged(LegacyPolicy, ViewRotation, bPolicyActive);
}

void UGKitCameraSyncComponent::RestoreCharacterMovementSettings(const bool bForgetCapturedSettings)
{
	if (!bCapturedCharacterMovementSettings) return;
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->bUseControllerRotationYaw = bOriginalUseControllerRotationYaw;
	}
	if (UCharacterMovementComponent* Movement = BoundCharacterMovement.Get())
	{
		Movement->bOrientRotationToMovement = bOriginalOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = bOriginalUseControllerDesiredRotation;
		Movement->RotationRate.Yaw = OriginalCharacterRotationRateYaw;
	}
	if (bForgetCapturedSettings)
	{
		BoundCharacterMovement.Reset();
		bCapturedCharacterMovementSettings = false;
	}
}

