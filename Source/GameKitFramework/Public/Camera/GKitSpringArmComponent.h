#pragma once

#include "CoreMinimal.h"
#include "Camera/GKitCameraTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "GKitSpringArmComponent.generated.h"

/** SpringArm evaluated by GKit's Director before camera POV calculation. */
UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent, DisplayName="GKit Spring Arm"))
class GAMEKITFRAMEWORK_API UGKitSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	UGKitSpringArmComponent(const FObjectInitializer& ObjectInitializer);
	void UpdateCameraArm(float DeltaTime, bool bSnap, float DesiredArmLength);
	void SetCollisionIgnoredActor(AActor* Actor);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(ToolTip="Inherit keeps the SpringArm's authored relative rotation and parent/controller inheritance. Override lets the Camera Operator drive its orbit rotation and disables external control-rotation writers while active."))
	EGKitArmRotationMode ArmRotationMode = EGKitArmRotationMode::Inherit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Arm Length", ClampMin="0.0", Units="cm"))
	float MinimumArmLength = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Arm Length", ClampMin="0.0", Units="cm"))
	float MaximumArmLength = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Use Arm Length Offset Range", ToolTip="When disabled, the authored Target Offset and Socket Offset stay constant. When enabled, each offset is interpolated between its minimum and maximum values using the current arm length."))
	bool bUseArmLengthOffsetRange = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Minimum Target Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm"))
	FVector MinimumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Maximum Target Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm"))
	FVector MaximumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Minimum Socket Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm"))
	FVector MinimumSocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Maximum Socket Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm"))
	FVector MaximumSocketOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Pitch", ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float MinimumPitch = -80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Pitch", ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float MaximumPitch = 80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Yaw", Units="deg"))
	float MinimumYaw = -180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Yaw", Units="deg"))
	float MaximumYaw = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Allow Boom Roll"))
	bool bAllowBoomRoll = false;

	/** How quickly the arm approaches a zoom distance selected from input. Zero applies zoom immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Arm", meta=(DisplayName="Zoom Interpolation Speed", ClampMin="0.0"))
	float ZoomInterpolationSpeed = 8.0f;

protected:
	virtual void UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag, bool bDoRotationLag, float DeltaTime) override;

private:
	TWeakObjectPtr<AActor> CollisionIgnoredActor;
};
