#include "Camera/GKitCameraSyncComponent.h"

#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitTargetCameraActor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraSync, Log, All);

namespace
{
	EGKitCameraControlPolicy ToLegacyCameraControlPolicy(const FGKitCameraPawnRotationPolicy& Policy)
	{
		if (Policy.bUseControllerRotationYaw || Policy.bUseControllerDesiredRotation)
		{
			return EGKitCameraControlPolicy::CameraFacing;
		}
		return Policy.bOrientRotationToMovement
			? EGKitCameraControlPolicy::MovementOriented
			: EGKitCameraControlPolicy::FreeLook;
	}

	void SetCharacterYawRateIfChanged(UCharacterMovementComponent* Movement, const float YawRate)
	{
		if (IsValid(Movement) && FMath::IsFinite(YawRate)
			&& !FMath::IsNearlyEqual(Movement->RotationRate.Yaw, YawRate, 0.1f))
		{
			Movement->RotationRate.Yaw = YawRate;
		}
	}
}

UGKitCameraSyncComponent::UGKitCameraSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	PrimaryComponentTick.EndTickGroup = TG_PrePhysics;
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
	if (!IsValid(Director))
	{
		UnbindCameraDirector(nullptr);
		return;
	}
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!IsValid(Pawn) || Pawn->GetController() != BoundController.Get())
	{
		UnbindCameraDirector(Director);
		return;
	}

	FGKitCameraPawnRotationPolicy Policy;
	if (!Director->GetActivePawnRotationPolicy(Policy))
	{
		if (bRotationPolicyActive)
		{
			ApplyPawnRotationPolicy(ActiveRotationPolicy, ActiveRotationInterpolationSpeed, false);
			BroadcastPawnCameraControlPolicy(Director->GetCameraControlPolicy(),
				Director->GetCameraControlViewRotation(), false);
		}
		return;
	}
	const float InterpolationSpeed = Director->GetActivePawnRotationInterpolationSpeed();
	if (!bRotationPolicyActive || Policy.ID != ActiveRotationPolicy.ID
		|| Policy.bUseControllerRotationYaw != ActiveRotationPolicy.bUseControllerRotationYaw
		|| Policy.bOrientRotationToMovement != ActiveRotationPolicy.bOrientRotationToMovement
		|| Policy.bUseControllerDesiredRotation != ActiveRotationPolicy.bUseControllerDesiredRotation
		|| !FMath::IsNearlyEqual(InterpolationSpeed, ActiveRotationInterpolationSpeed))
	{
		ApplyPawnRotationPolicy(Policy, InterpolationSpeed, true);
	}
	const FRotator ViewRotation = Director->GetCameraControlViewRotation();
	BroadcastPawnCameraControlPolicy(ToLegacyCameraControlPolicy(Policy), ViewRotation, true);

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = BoundCharacterMovement.Get();
	if (!IsValid(Character) || !IsValid(Movement) || !bRotationPolicyActive) return;
	UpdateCharacterMovementRotationRate(Character, Movement);
}

void UGKitCameraSyncComponent::BindCameraDirector(AGKitCameraDirector* Director)
{
	if (!IsValid(Director) || Director == BoundDirector.Get())
	{
		if (IsValid(Director))
		{
			SetComponentTickEnabled(true);
			HandleCameraControlPolicyChanged(Director->GetCameraControlPolicy(), Director->GetCameraControlViewRotation());
		}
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
	SetComponentTickEnabled(true);
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			BoundCharacterMovement = Movement;
			// CharacterMovement uses TG_PrePhysics too; this prerequisite applies dynamic yaw-rate
			// updates before its PhysicsRotation step instead of one frame later.
			Movement->AddTickPrerequisiteComponent(this);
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
	bRotationPolicyActive = false;
	bHasNotifiedPawnPolicy = false;
	SetComponentTickEnabled(false);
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
	ApplyCameraControlPolicy(Policy, ViewRotation);
}

void UGKitCameraSyncComponent::ApplyCameraControlPolicy(
	const EGKitCameraControlPolicy Policy, const FRotator ViewRotation)
{
	AGKitCameraDirector* Director = BoundDirector.Get();
	FGKitCameraPawnRotationPolicy RotationPolicy;
	const bool bHasDetailedPolicy = IsValid(Director) && Director->GetActivePawnRotationPolicy(RotationPolicy);
	if (bHasDetailedPolicy)
	{
		ApplyPawnRotationPolicy(RotationPolicy, Director->GetActivePawnRotationInterpolationSpeed(), true);
		BroadcastPawnCameraControlPolicy(ToLegacyCameraControlPolicy(RotationPolicy), ViewRotation, true);
		return;
	}
	if (bRotationPolicyActive)
	{
		ApplyPawnRotationPolicy(ActiveRotationPolicy, ActiveRotationInterpolationSpeed, false);
	}
	BroadcastPawnCameraControlPolicy(Policy, ViewRotation, false);
}

void UGKitCameraSyncComponent::ApplyPawnRotationPolicy(
	const FGKitCameraPawnRotationPolicy& Policy, const float InterpolationSpeed, const bool bPolicyActive)
{
	const bool bWasPolicyActive = bRotationPolicyActive;
	const bool bPolicyFlagsChanged = !bWasPolicyActive
		|| Policy.bUseControllerRotationYaw != ActiveRotationPolicy.bUseControllerRotationYaw
		|| Policy.bOrientRotationToMovement != ActiveRotationPolicy.bOrientRotationToMovement
		|| Policy.bUseControllerDesiredRotation != ActiveRotationPolicy.bUseControllerDesiredRotation;
	if (bPolicyActive)
	{
		ActiveRotationPolicy = Policy;
		ActiveRotationInterpolationSpeed = FMath::IsFinite(InterpolationSpeed)
			? FMath::Max(0.0f, InterpolationSpeed)
			: 0.0f;
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()); IsValid(Character) && bCapturedCharacterMovementSettings)
	{
		UCharacterMovementComponent* Movement = BoundCharacterMovement.Get();
		if (!bPolicyActive)
		{
			if (bWasPolicyActive) RestoreCharacterMovementSettings();
		}
		else if (IsValid(Movement) && bPolicyFlagsChanged)
		{
			Character->bUseControllerRotationYaw = Policy.bUseControllerRotationYaw;
			Movement->bUseControllerDesiredRotation = Policy.bUseControllerDesiredRotation;
			Movement->bOrientRotationToMovement = Policy.bOrientRotationToMovement;
			if (!Policy.bOrientRotationToMovement && !Policy.bUseControllerDesiredRotation)
			{
				SetCharacterYawRateIfChanged(Movement, OriginalCharacterRotationRateYaw);
			}
		}
	}
	bRotationPolicyActive = bPolicyActive;
}

void UGKitCameraSyncComponent::BroadcastPawnCameraControlPolicy(
	const EGKitCameraControlPolicy Policy, const FRotator ViewRotation, const bool bPolicyActive)
{
	if (ViewRotation.ContainsNaN()) return;
	if (bHasNotifiedPawnPolicy && LastNotifiedPolicy == Policy
		&& bLastNotifiedPolicyActive == bPolicyActive
		&& LastNotifiedViewRotation.Equals(ViewRotation, 0.05f)) return;

	LastNotifiedPolicy = Policy;
	bLastNotifiedPolicyActive = bPolicyActive;
	LastNotifiedViewRotation = ViewRotation;
	bHasNotifiedPawnPolicy = true;
	OnPawnCameraControlPolicyChanged(Policy, ViewRotation, bPolicyActive);
}

void UGKitCameraSyncComponent::UpdateCharacterMovementRotationRate(
	ACharacter* Character, UCharacterMovementComponent* Movement)
{
	if (!IsValid(Character) || !IsValid(Movement) || !bRotationPolicyActive) return;
	if (!ActiveRotationPolicy.bOrientRotationToMovement && !ActiveRotationPolicy.bUseControllerDesiredRotation) return;

	float DesiredYawRate = 0.0f;
	if (ActiveRotationInterpolationSpeed <= 0.0f)
	{
		DesiredYawRate = 36000.0f;
	}
	else
	{
		float TargetYaw = 0.0f;
		bool bHasTargetYaw = false;
		if (ActiveRotationPolicy.bOrientRotationToMovement)
		{
			FVector MoveDirection = Character->GetPendingMovementInputVector().GetSafeNormal2D();
			if (MoveDirection.IsNearlyZero()) MoveDirection = Movement->GetCurrentAcceleration().GetSafeNormal2D();
			if (MoveDirection.IsNearlyZero()) MoveDirection = Character->GetVelocity().GetSafeNormal2D();
			if (!MoveDirection.IsNearlyZero())
			{
				TargetYaw = MoveDirection.Rotation().Yaw;
				bHasTargetYaw = true;
			}
		}
		else if (ActiveRotationPolicy.bUseControllerDesiredRotation)
		{
			if (const AController* Controller = Character->GetController())
			{
				const FRotator ControlRotation = Controller->GetControlRotation();
				if (!ControlRotation.ContainsNaN())
				{
					TargetYaw = ControlRotation.Yaw;
					bHasTargetYaw = true;
				}
			}
		}

		if (bHasTargetYaw)
		{
			const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, TargetYaw));
			DesiredYawRate = FMath::Clamp(YawError * ActiveRotationInterpolationSpeed, 0.0f, 36000.0f);
		}
	}

	SetCharacterYawRateIfChanged(Movement, DesiredYawRate);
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
		if (bForgetCapturedSettings) Movement->RemoveTickPrerequisiteComponent(this);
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

