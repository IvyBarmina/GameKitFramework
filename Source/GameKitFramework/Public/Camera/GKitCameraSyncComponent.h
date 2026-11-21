#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "Camera/GKitCameraContextDefinition.h"
#include "GKitCameraSyncComponent.generated.h"

class AActor;
class ACharacter;
class AController;
class AGKitCameraDirector;
class UCharacterMovementComponent;

/** Pawn-local substitutions for a registered Camera Context. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitPawnCameraContextOverride
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Context", ToolTip="The exact Context Data Asset whose settings this Pawn replaces."))
	TObjectPtr<UGKitCameraContextDefinition> Context = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Override Rig Class", ToolTip="Optional rig class used instead of the context's default rig."))
	TSubclassOf<AActor> RigClassOverride;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Override Initial Mode", ToolTip="Optional profile selected from the Operator on the override rig, or the Context's Default Rig when no rig override is set."))
	FName InitialModeOverride = NAME_None;
};

/** Optional Pawn provider for context overrides and camera rotation policy application. */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent, DisplayName="GKit Camera Sync"))
class GAMEKITFRAMEWORK_API UGKitCameraSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraSyncComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(TitleProperty="Context"))
	TArray<FGKitPawnCameraContextOverride> ContextOverrides;

	/** Called only by the possessing Director. Repeated binding to the same Director is safe. */
	void BindCameraDirector(AGKitCameraDirector* Director);
	void UnbindCameraDirector(AGKitCameraDirector* Director);

	UFUNCTION(BlueprintPure, Category="GKit|Camera Sync")
	AGKitCameraDirector* GetCameraDirector() const { return BoundDirector.Get(); }

	UFUNCTION(BlueprintPure, Category="GKit|Camera Sync")
	AController* GetOwningController() const { return BoundController.Get(); }

	const FGKitPawnCameraContextOverride* FindContextOverride(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const;

	/** Extension hook for non-Character Pawns with their own rotation contract. */
	UFUNCTION(BlueprintImplementableEvent, Category="GKit|Camera Sync")
	void OnPawnCameraControlPolicyChanged(EGKitCameraControlPolicy Policy, FRotator ViewRotation, bool bPolicyActive);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleCameraControlPolicyChanged(EGKitCameraControlPolicy Policy, FRotator ViewRotation);

	void ApplyCameraControlPolicy(EGKitCameraControlPolicy Policy, FRotator ViewRotation);
	void ApplyPawnRotationPolicy(const FGKitCameraPawnRotationPolicy& Policy, float InterpolationSpeed,
		bool bPolicyActive);
	void BroadcastPawnCameraControlPolicy(EGKitCameraControlPolicy Policy, FRotator ViewRotation, bool bPolicyActive);
	void UpdateCharacterMovementRotationRate(ACharacter* Character, UCharacterMovementComponent* Movement);
	void RestoreCharacterMovementSettings(bool bForgetCapturedSettings = false);

	TWeakObjectPtr<AGKitCameraDirector> BoundDirector;
	TWeakObjectPtr<AController> BoundController;
	TWeakObjectPtr<UCharacterMovementComponent> BoundCharacterMovement;
	bool bCapturedCharacterMovementSettings = false;
	bool bOriginalUseControllerRotationYaw = false;
	bool bOriginalOrientRotationToMovement = false;
	bool bOriginalUseControllerDesiredRotation = false;
	float OriginalCharacterRotationRateYaw = 0.0f;
	FGKitCameraPawnRotationPolicy ActiveRotationPolicy;
	float ActiveRotationInterpolationSpeed = 8.0f;
	bool bRotationPolicyActive = false;
	EGKitCameraControlPolicy LastNotifiedPolicy = EGKitCameraControlPolicy::FreeLook;
	FRotator LastNotifiedViewRotation = FRotator::ZeroRotator;
	bool bLastNotifiedPolicyActive = false;
	bool bHasNotifiedPawnPolicy = false;
};
