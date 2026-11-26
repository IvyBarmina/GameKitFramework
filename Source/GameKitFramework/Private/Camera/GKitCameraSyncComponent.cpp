#include "Camera/GKitCameraSyncComponent.h"

#include "Camera/GKitCameraDirector.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraSync, Log, All);

UGKitCameraSyncComponent::UGKitCameraSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitCameraSyncComponent::BindCameraDirector(AGKitCameraDirector* Director)
{
	if (BoundDirector.Get() == Director) return;
	UnbindCameraDirector(BoundDirector.Get());
	if (!IsValid(Director)) return;
	BoundDirector = Director;
	BoundController = Director->GetOwningController();
	ApplyCameraState(FRotator::ZeroRotator, false);
}

void UGKitCameraSyncComponent::UnbindCameraDirector(AGKitCameraDirector* Director)
{
	if (IsValid(Director) && BoundDirector.Get() != Director) return;
	RestoreCharacterSettings();
	BoundDirector.Reset();
	BoundController.Reset();
}

void UGKitCameraSyncComponent::ApplyCameraState(const FRotator& FinalRotation, const bool bCameraActive,
	const bool bAllowControllerWrite)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	AController* Controller = IsValid(Pawn) ? Pawn->GetController() : nullptr;
	if (!IsValid(Controller) || !Controller->IsLocalController() || Controller != BoundController.Get()) Controller = nullptr;
	if (bCameraActive && ControllerRotationSync == EGKitCameraControllerRotationSync::CameraToController
		&& IsValid(Controller) && !FinalRotation.ContainsNaN())
	{
		if (bAllowControllerWrite)
		{
			bWarnedControllerFeedback = false;
			if (!Controller->GetControlRotation().Equals(FinalRotation, 0.01f)) Controller->SetControlRotation(FinalRotation);
		}
		else if (!bWarnedControllerFeedback)
		{
			UE_LOG(LogGKitCameraSync, Warning, TEXT("CameraSync CameraToController was skipped because the active rig reads Control Rotation; enabling both directions would create a camera/controller feedback loop."));
			bWarnedControllerFeedback = true;
		}
	}

	ACharacter* Character = Cast<ACharacter>(Pawn);
	UCharacterMovementComponent* Movement = IsValid(Character) ? Character->GetCharacterMovement() : nullptr;
	if (bCameraActive && bOverrideRotationPolicies && IsValid(Character) && IsValid(Movement))
	{
		ApplyCharacterSettings(Character, Movement);
	}
	else RestoreCharacterSettings();
}

void UGKitCameraSyncComponent::ApplyCharacterSettings(ACharacter* Character, UCharacterMovementComponent* Movement)
{
	const bool bNewCharacter = BoundCharacter.Get() != Character || BoundMovement.Get() != Movement;
	if (bNewCharacter)
	{
		RestoreCharacterSettings();
		BoundCharacter = Character;
		BoundMovement = Movement;
		bOriginalUseControllerRotationYaw = Character->bUseControllerRotationYaw;
		bOriginalOrientRotationToMovement = Movement->bOrientRotationToMovement;
		bOriginalUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
		OriginalRotationRate = Movement->RotationRate;
		bCapturedSettings = true;
		bWarnedExternalChange = false;
	}
	else if (Character->bUseControllerRotationYaw != bLastAppliedUseControllerRotationYaw
		|| Movement->bOrientRotationToMovement != bLastAppliedOrientRotationToMovement
		|| Movement->bUseControllerDesiredRotation != bLastAppliedUseControllerDesiredRotation
		|| !Movement->RotationRate.Equals(LastAppliedRotationRate))
	{
		if (!bWarnedExternalChange)
		{
			UE_LOG(LogGKitCameraSync, Warning, TEXT("Character rotation settings changed externally while CameraSync override was active; leaving the external values in place."));
			bWarnedExternalChange = true;
		}
		return;
	}
	Character->bUseControllerRotationYaw = bUseControllerRotationYaw;
	Movement->bOrientRotationToMovement = bOrientRotationToMovement;
	Movement->bUseControllerDesiredRotation = bUseControllerDesiredRotation;
	Movement->RotationRate = RotationRate;
	bLastAppliedUseControllerRotationYaw = bUseControllerRotationYaw;
	bLastAppliedOrientRotationToMovement = bOrientRotationToMovement;
	bLastAppliedUseControllerDesiredRotation = bUseControllerDesiredRotation;
	LastAppliedRotationRate = RotationRate;
}

void UGKitCameraSyncComponent::RestoreCharacterSettings()
{
	ACharacter* Character = BoundCharacter.Get();
	UCharacterMovementComponent* Movement = BoundMovement.Get();
	if (bCapturedSettings && IsValid(Character) && IsValid(Movement))
	{
		if (Character->bUseControllerRotationYaw == bLastAppliedUseControllerRotationYaw)
			Character->bUseControllerRotationYaw = bOriginalUseControllerRotationYaw;
		else UE_LOG(LogGKitCameraSync, Warning, TEXT("Character yaw policy changed externally while CameraSync override was active; preserving the external value."));
		if (Movement->bOrientRotationToMovement == bLastAppliedOrientRotationToMovement)
			Movement->bOrientRotationToMovement = bOriginalOrientRotationToMovement;
		else UE_LOG(LogGKitCameraSync, Warning, TEXT("OrientRotationToMovement changed externally while CameraSync override was active; preserving the external value."));
		if (Movement->bUseControllerDesiredRotation == bLastAppliedUseControllerDesiredRotation)
			Movement->bUseControllerDesiredRotation = bOriginalUseControllerDesiredRotation;
		else UE_LOG(LogGKitCameraSync, Warning, TEXT("UseControllerDesiredRotation changed externally while CameraSync override was active; preserving the external value."));
		if (Movement->RotationRate.Equals(LastAppliedRotationRate)) Movement->RotationRate = OriginalRotationRate;
		else UE_LOG(LogGKitCameraSync, Warning, TEXT("CharacterMovement RotationRate changed externally while CameraSync override was active; preserving the external value."));
	}
	bCapturedSettings = false;
	BoundCharacter.Reset();
	BoundMovement.Reset();
}

void UGKitCameraSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindCameraDirector(BoundDirector.Get());
	Super::EndPlay(EndPlayReason);
}
