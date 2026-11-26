#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraSyncComponent.generated.h"

class ACharacter;
class AController;
class AGKitCameraDirector;
class UCharacterMovementComponent;

/** Optional bridge from the active camera to its owning local Controller. */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent, DisplayName="GKit Camera Sync"))
class GAMEKITFRAMEWORK_API UGKitCameraSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraSyncComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync", meta=(ToolTip="Whether the active camera writes its final composed rotation to the local Controller. None is the default and leaves ControlRotation unchanged."))
	EGKitCameraControllerRotationSync ControllerRotationSync = EGKitCameraControllerRotationSync::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync|Override Rotation Policies", meta=(ToolTip="Temporarily apply the explicit Character and CharacterMovement values below while this camera controls the Pawn. Disabled by default; original values are restored on release or Pawn change."))
	bool bOverrideRotationPolicies = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync|Override Rotation Policies", meta=(EditCondition="bOverrideRotationPolicies", EditConditionHides))
	bool bUseControllerRotationYaw = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync|Override Rotation Policies", meta=(EditCondition="bOverrideRotationPolicies", EditConditionHides))
	bool bOrientRotationToMovement = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync|Override Rotation Policies", meta=(EditCondition="bOverrideRotationPolicies", EditConditionHides))
	bool bUseControllerDesiredRotation = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Sync|Override Rotation Policies", meta=(EditCondition="bOverrideRotationPolicies", EditConditionHides, ToolTip="Literal CharacterMovement RotationRate value applied while the override is active."))
	FRotator RotationRate = FRotator(0.0f, 540.0f, 0.0f);

	void BindCameraDirector(AGKitCameraDirector* Director);
	void UnbindCameraDirector(AGKitCameraDirector* Director);
	void ApplyCameraState(const FRotator& FinalRotation, bool bCameraActive, bool bAllowControllerWrite = false);
	AController* GetOwningController() const { return BoundController.Get(); }
	AGKitCameraDirector* GetCameraDirector() const { return BoundDirector.Get(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyCharacterSettings(ACharacter* Character, UCharacterMovementComponent* Movement);
	void RestoreCharacterSettings();

	TWeakObjectPtr<AGKitCameraDirector> BoundDirector;
	TWeakObjectPtr<AController> BoundController;
	TWeakObjectPtr<ACharacter> BoundCharacter;
	TWeakObjectPtr<UCharacterMovementComponent> BoundMovement;
	bool bCapturedSettings = false;
	bool bWarnedExternalChange = false;
	bool bWarnedControllerFeedback = false;
	bool bOriginalUseControllerRotationYaw = false;
	bool bOriginalOrientRotationToMovement = false;
	bool bOriginalUseControllerDesiredRotation = false;
	FRotator OriginalRotationRate = FRotator::ZeroRotator;
	bool bLastAppliedUseControllerRotationYaw = false;
	bool bLastAppliedOrientRotationToMovement = false;
	bool bLastAppliedUseControllerDesiredRotation = false;
	FRotator LastAppliedRotationRate = FRotator::ZeroRotator;
};
