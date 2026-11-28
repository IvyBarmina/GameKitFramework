#pragma once

#include "CoreMinimal.h"
#include "Camera/GKitCameraTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "GKitSpringArmComponent.generated.h"

/** UE SpringArm whose location and collision result are advanced by its Camera Operator before POV calculation. The Operator disables this component's normal Tick while it owns arm evaluation. */
UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent, DisplayName="GKit Spring Arm", ToolTip="SpringArm evaluated by the Camera Operator before camera POV calculation. It uses the Operator's Anchor and rotation source when configured."))
class GAMEKITFRAMEWORK_API UGKitSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	UGKitSpringArmComponent(const FObjectInitializer& ObjectInitializer);
	void UpdateCameraArm(float DeltaTime, bool bSnap, float DesiredArmLength);
	void SetCollisionIgnoredActor(AActor* Actor);
	/** Draws the arm pivot, unobstructed endpoint and collision-resolved camera point for one frame. */
	void DrawDebugArm() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="SpringArm Rotation Owner", ToolTip="Choose who supplies this SpringArm's rotation. Inherit uses its authored relative rotation and UE parent/Pawn Control Rotation flags. Override lets Camera Operator write this arm's relative rotation during evaluation from rig Look input. This does not change the Anchor's Rotation Binding or the Pawn's movement settings."))
	EGKitArmRotationMode ArmRotationMode = EGKitArmRotationMode::Inherit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Arm Length", ClampMin="0.0", Units="cm", ToolTip="Shortest Target Arm Length reached by Camera Operator Zoom. Also selects the minimum point of the arm-length offset interpolation."))
	float MinimumArmLength = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Arm Length", ClampMin="0.0", Units="cm", ToolTip="Longest Target Arm Length reached by Camera Operator Zoom. Also selects the maximum point of the arm-length offset interpolation."))
	float MaximumArmLength = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Use Arm Length Offset Range", ToolTip="When disabled, the authored Target Offset and Socket Offset stay constant. When enabled, each offset is interpolated between its minimum and maximum values using the current arm length."))
	bool bUseArmLengthOffsetRange = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Minimum Target Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm", ToolTip="Target pivot offset at Minimum Arm Length. Interpolated component-wise toward Maximum Target Offset."))
	FVector MinimumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Maximum Target Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm", ToolTip="Target pivot offset at Maximum Arm Length. Interpolated component-wise from Minimum Target Offset."))
	FVector MaximumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Minimum Socket Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm", ToolTip="Camera socket offset at Minimum Arm Length. Interpolated component-wise toward Maximum Socket Offset."))
	FVector MinimumSocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(DisplayName="Maximum Socket Offset", EditCondition="bUseArmLengthOffsetRange", EditConditionHides, Units="cm", ToolTip="Camera socket offset at Maximum Arm Length. Interpolated component-wise from Minimum Socket Offset."))
	FVector MaximumSocketOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Pitch", ClampMin="-89.0", ClampMax="89.0", Units="deg", ToolTip="Lower pitch limit for SpringArm Look input."))
	float MinimumPitch = -80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Pitch", ClampMin="-89.0", ClampMax="89.0", Units="deg", ToolTip="Upper pitch limit for SpringArm Look input."))
	float MaximumPitch = 80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Minimum Yaw", Units="deg", ToolTip="Lower yaw limit for SpringArm Look input. Set a full range such as -180 to 180 to allow a complete orbit."))
	float MinimumYaw = -180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Maximum Yaw", Units="deg", ToolTip="Upper yaw limit for SpringArm Look input."))
	float MaximumYaw = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Arm", meta=(DisplayName="Allow Boom Roll", ToolTip="Allow Look input or authored rotation to retain roll on the arm. When disabled, SpringArm Look input clears roll."))
	bool bAllowBoomRoll = false;

	/** How quickly the Operator-evaluated arm approaches the zoom distance selected by input. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Arm", meta=(DisplayName="Zoom Interpolation Speed", ClampMin="0.0", ToolTip="How quickly Camera Operator arm evaluation approaches the input-selected Target Arm Length. Zero applies the selected length immediately; it does not control Damped Track or collision response."))
	float ZoomInterpolationSpeed = 8.0f;

	/** How quickly Operator-supplied rotation targets are applied to this arm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Arm", meta=(DisplayName="Rotation Interpolation Speed", ClampMin="0.0", ToolTip="How quickly Camera Operator arm evaluation approaches Look or operator-supplied Controller rotation targets. Zero applies the selected rotation immediately. This does not control Anchor or Aim Target tracking damping."))
	float RotationInterpolationSpeed = 0.0f;

protected:
	virtual void BeginPlay() override;
	virtual void UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag, bool bDoRotationLag, float DeltaTime) override;

private:
	TWeakObjectPtr<AActor> CollisionIgnoredActor;
	bool bWarnedIgnoredLagSettings = false;
};
