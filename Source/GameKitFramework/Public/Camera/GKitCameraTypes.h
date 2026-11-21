#pragma once

#include "CoreMinimal.h"
#include "GKitCameraTypes.generated.h"

UENUM(BlueprintType)
enum class EGKitCameraMode : uint8
{
	None,
	Scene,
	Follow,
	Orbit,
	CustomRig,
	ThirdPerson
};

UENUM(BlueprintType)
enum class EGKitThirdPersonStance : uint8
{
	Lowered,
	Armed,
	Aiming
};

UENUM(BlueprintType)
enum class EGKitCameraControlPolicy : uint8
{
	FreeLook,
	MovementOriented,
	CameraFacing
};

UENUM(BlueprintType)
enum class EGKitCameraControlRotationSyncPolicy : uint8
{
	CameraLook UMETA(DisplayName="Camera Look", ToolTip="Synchronize PlayerController ControlRotation with the Camera Operator's logical view direction."),
	Preserve UMETA(DisplayName="Preserve", ToolTip="Do not write camera-driven values to PlayerController ControlRotation.")
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraPawnRotationPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pawn Rotation", meta=(DisplayName="ID", FormerlySerializedAs="PolicyId", ToolTip="Stable identifier used by Camera Modes on this Operator."))
	FName ID = TEXT("Independent");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pawn Rotation", meta=(DisplayName="Use Controller Rotation Yaw", ToolTip="Applied to the Pawn. When enabled, the Pawn follows Controller yaw. Camera-to-ControlRotation synchronization is configured separately in Control Rotation Sync Policy."))
	bool bUseControllerRotationYaw = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pawn Rotation", meta=(DisplayName="Orient Rotation to Movement", ToolTip="Applied to CharacterMovement. When enabled, a Character turns toward its movement direction."))
	bool bOrientRotationToMovement = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pawn Rotation", meta=(DisplayName="Use Controller Desired Rotation", ToolTip="Applied to CharacterMovement. When enabled, CharacterMovement rotates toward the Controller's desired yaw."))
	bool bUseControllerDesiredRotation = false;
};

UENUM(BlueprintType)
enum class EGKitCameraShoulderSide : uint8
{
	Left,
	Right
};

UENUM(BlueprintType)
enum class EGKitCameraTrackingSource : uint8
{
	Actor,
	Component,
	Socket,
	WorldPoint
};

UENUM(BlueprintType)
enum class EGKitCameraOffsetSpace : uint8
{
	World,
	TargetLocal
};

UENUM(BlueprintType)
enum class EGKitCameraTrackingSlot : uint8
{
	CameraAnchor,
	AimTarget
};

UENUM(BlueprintType)
enum class EGKitArmRotationMode : uint8
{
	Inherit UMETA(DisplayName="Inherit", ToolTip="Use the SpringArm's authored relative rotation and normal parent/Controller inheritance. The Operator does not apply orbit input to the arm."),
	Override UMETA(DisplayName="Override", ToolTip="Let the Camera Operator own the SpringArm orbit rotation. Orbit Look input is applied to the arm and external Controller rotation is not used as a second writer.")
};

UENUM(BlueprintType)
enum class EGKitCameraAimMode : uint8
{
	Inherit,
	LookAt,
	Controlled
};

UENUM(BlueprintType)
enum class EGKitCameraInputRouting : uint8
{
	None,
	SpringArm,
	Camera
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraTrackingSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking")
	EGKitCameraOffsetSpace OffsetSpace = EGKitCameraOffsetSpace::TargetLocal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(Units="cm"))
	FVector PositionOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(Units="deg"))
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0"))
	float PositionDampingSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0"))
	float RotationDampingSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0", Units="s"))
	float VelocityLookAheadSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0", Units="cm"))
	float MaximumLookAheadDistance = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0"))
	float LookAheadDampingSpeed = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0", Units="s"))
	float StopReturnDuration = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking")
	bool bTrackTargetRotation = true;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraAnchorTrackingOverride
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor Tracking") bool bOverride = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor Tracking", meta=(EditCondition="bOverride", EditConditionHides)) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor Tracking", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ShowOnlyInnerProperties)) FGKitCameraTrackingSettings Settings;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraSpringArmOverride
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing") bool bOverride = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride", EditConditionHides)) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ToolTip="Inherit keeps the SpringArm's authored relative rotation and parent/controller inheritance. Override lets the Camera Operator drive the orbit rotation and disables external rotation writers while active.")) EGKitArmRotationMode RotationMode = EGKitArmRotationMode::Override;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled && RotationMode == EGKitArmRotationMode::Inherit", EditConditionHides, DisplayName="Override SpringArm Relative Rotation", ToolTip="Changes the authored relative SpringArm angle for this Mode while retaining inherited rotation ownership. Useful for fixed-angle views such as isometric cameras.")) bool bOverrideRelativeRotation = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled && RotationMode == EGKitArmRotationMode::Inherit && bOverrideRelativeRotation", EditConditionHides, Units="deg", DisplayName="SpringArm Relative Rotation")) FRotator RelativeRotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="0.0", Units="cm")) float ArmLength = 500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="0.0", Units="cm")) float MinimumArmLength = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="cm")) float MaximumArmLength = 1800.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="cm")) FVector TargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="cm")) FVector SocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) bool bDoCollisionTest = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) bool bEnableCameraLag = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled && bEnableCameraLag", EditConditionHides, ClampMin="0.0")) float CameraLagSpeed = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled && bEnableCameraLag", EditConditionHides, ClampMin="0.0", Units="cm")) float CameraLagMaxDistance = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) bool bEnableCameraRotationLag = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled && bEnableCameraRotationLag", EditConditionHides, ClampMin="0.0")) float CameraRotationLagSpeed = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="-89.0", ClampMax="89.0", Units="deg")) float MinimumPitch = -80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="-89.0", ClampMax="89.0", Units="deg")) float MaximumPitch = 80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="deg")) float MinimumYaw = -180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="deg")) float MaximumYaw = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) bool bAllowBoomRoll = false;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraAimOverride
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aim Target / Aiming") bool bOverride = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aim Target / Aiming", meta=(EditCondition="bOverride", EditConditionHides)) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aim Target / Aiming", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) bool bUseAimTarget = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aim Target / Aiming", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ShowOnlyInnerProperties)) FGKitCameraTrackingSettings TrackingSettings;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraLensOverride
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens") bool bOverride = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride", EditConditionHides)) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) EGKitCameraAimMode AimMode = EGKitCameraAimMode::Inherit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="1.0", ClampMax="179.0", Units="deg")) float FieldOfView = 90.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="cm")) FVector CameraOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="deg")) FRotator CameraRotationOffset = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, Units="deg")) FRotator ControlledCameraRotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, DisplayName="Override Arm-Length Offset Range", ToolTip="When enabled, this Mode replaces the rig's SpringArm Target and Socket Offset range settings.")) bool bOverrideArmLengthOffsetRange = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && bOverrideArmLengthOffsetRange", EditConditionHides, DisplayName="Use Arm-Length Offset Range", ToolTip="When off, the SpringArm uses the single Target Offset and Socket Offset from SpringArm / Framing.")) bool bUseArmLengthOffsetRange = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && bOverrideArmLengthOffsetRange && bUseArmLengthOffsetRange", EditConditionHides, Units="cm", DisplayName="Minimum Target Offset")) FVector MinimumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && bOverrideArmLengthOffsetRange && bUseArmLengthOffsetRange", EditConditionHides, Units="cm", DisplayName="Maximum Target Offset")) FVector MaximumTargetOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && bOverrideArmLengthOffsetRange && bUseArmLengthOffsetRange", EditConditionHides, Units="cm", DisplayName="Minimum Socket Offset")) FVector MinimumSocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && bOverrideArmLengthOffsetRange && bUseArmLengthOffsetRange", EditConditionHides, Units="cm", DisplayName="Maximum Socket Offset")) FVector MaximumSocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && AimMode == EGKitCameraAimMode::LookAt", EditConditionHides, ClampMin="0.0")) float CameraAimDampingSpeed = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(EditCondition="bOverride && bEnabled && AimMode == EGKitCameraAimMode::LookAt", EditConditionHides)) bool bPreserveAimRoll = true;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraControlOverride
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy") bool bOverride = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(EditCondition="bOverride", EditConditionHides)) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(EditCondition="bOverride && bEnabled", EditConditionHides)) EGKitCameraInputRouting InputRouting = EGKitCameraInputRouting::SpringArm;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, GetOptions="GetAvailablePawnRotationPolicyOptions", DisplayName="Pawn Rotation Policy", ToolTip="Select a Pawn Rotation Policy authored on this Camera Operator.")) FName PawnRotationPolicyId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, ClampMin="0.0", DisplayName="Pawn Rotation Interpolation Speed", ToolTip="Scales CharacterMovement yaw turn speed when movement or controller-desired rotation owns facing. Zero applies rotation immediately. Direct Use Controller Rotation Yaw bypasses this interpolation.")) float PawnRotationInterpolationSpeed = 8.0f;
	/** Kept under the original serialized name so existing rig Blueprints retain their authored policy until migrated. */
	UPROPERTY() EGKitCameraControlPolicy PawnRotationIntent = EGKitCameraControlPolicy::FreeLook;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(EditCondition="bOverride && bEnabled", EditConditionHides, DisplayName="Control Rotation Sync Policy", ToolTip="Camera Look synchronizes ControlRotation with the Operator's logical view rotation. Preserve leaves ControlRotation untouched."))
	EGKitCameraControlRotationSyncPolicy ControlRotationSyncPolicy = EGKitCameraControlRotationSyncPolicy::CameraLook;
};

/** A mode stores only authored groups that differ from its rig's component defaults. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraOperatorProfile
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mode") FName ModeId = TEXT("Exploration");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor Tracking", meta=(ShowOnlyInnerProperties)) FGKitCameraAnchorTrackingOverride AnchorTracking;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpringArm / Framing", meta=(ShowOnlyInnerProperties)) FGKitCameraSpringArmOverride SpringArm;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aim Target / Aiming", meta=(ShowOnlyInnerProperties)) FGKitCameraAimOverride Aiming;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera / Lens", meta=(ShowOnlyInnerProperties)) FGKitCameraLensOverride Camera;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Control / Pawn Policy", meta=(ShowOnlyInnerProperties)) FGKitCameraControlOverride Control;
};

/** Runtime effective values after rig defaults, mode overrides and profile blending. */
USTRUCT()
struct GAMEKITFRAMEWORK_API FGKitCameraOperatorSettings
{
	GENERATED_BODY()
	FGKitCameraTrackingSettings AnchorTracking;
	FGKitCameraTrackingSettings AimTracking;
	EGKitArmRotationMode ArmRotationMode = EGKitArmRotationMode::Inherit;
	FRotator BoomRelativeRotation = FRotator::ZeroRotator;
	float ArmLength = 500.0f;
	float MinimumArmLength = 100.0f;
	float MaximumArmLength = 1800.0f;
	FVector TargetOffset = FVector::ZeroVector;
	FVector SocketOffset = FVector::ZeroVector;
	bool bUseArmLengthOffsetRange = false;
	FVector MinimumTargetOffset = FVector::ZeroVector;
	FVector MaximumTargetOffset = FVector::ZeroVector;
	FVector MinimumSocketOffset = FVector::ZeroVector;
	FVector MaximumSocketOffset = FVector::ZeroVector;
	bool bDoCollisionTest = true;
	bool bEnableCameraLag = false;
	float CameraLagSpeed = 12.0f;
	float CameraLagMaxDistance = 0.0f;
	bool bEnableCameraRotationLag = false;
	float CameraRotationLagSpeed = 12.0f;
	float MinimumPitch = -80.0f;
	float MaximumPitch = 80.0f;
	float MinimumYaw = -180.0f;
	float MaximumYaw = 180.0f;
	bool bAllowBoomRoll = false;
	bool bAnchorEnabled = true;
	bool bSpringArmEnabled = true;
	bool bUseAimTarget = true;
	EGKitCameraAimMode AimMode = EGKitCameraAimMode::Inherit;
	bool bAimingEnabled = true;
	float FieldOfView = 90.0f;
	FVector CameraOffset = FVector::ZeroVector;
	FRotator CameraRotationOffset = FRotator::ZeroRotator;
	FRotator ControlledCameraRotation = FRotator::ZeroRotator;
	float CameraAimDampingSpeed = 12.0f;
	bool bPreserveAimRoll = true;
	bool bCameraEnabled = true;
	EGKitCameraInputRouting InputRouting = EGKitCameraInputRouting::SpringArm;
	EGKitCameraControlRotationSyncPolicy ControlRotationSyncPolicy = EGKitCameraControlRotationSyncPolicy::CameraLook;
	FGKitCameraPawnRotationPolicy PawnRotationPolicy;
	float PawnRotationInterpolationSpeed = 8.0f;
	bool bControlEnabled = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCameraControlPolicyChanged, EGKitCameraControlPolicy, Policy, FRotator, ViewRotation);

UENUM(BlueprintType)
enum class EGKitCinematicEndReason : uint8
{
	Finished,
	Skipped,
	Cancelled,
	Interrupted
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitTemporaryCameraPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bBlockGameplayInput = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bBlockUIInput = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bHideGameplayHUD = false;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCinematicInputPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bBlockGameplayInput = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bBlockUIInput = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bHideGameplayHUD = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bSkippable = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCinematicEnded, EGKitCinematicEndReason, Reason);
