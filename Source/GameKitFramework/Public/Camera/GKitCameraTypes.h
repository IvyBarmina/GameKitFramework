#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GKitCameraTypes.generated.h"

class AActor;
class ALevelSequenceActor;
class ULevelSequence;
class UCameraComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class EGKitCinematicBindingRole : uint8
{
	CurrentPawn UMETA(DisplayName="Current Possessed Pawn", ToolTip="Bind this Sequence tag to the Pawn currently possessed by the selected local PlayerController."),
	ExplicitActor UMETA(DisplayName="Explicit Actor", ToolTip="Bind this Sequence tag to the Actor assigned in this row."),
	CueOwner UMETA(DisplayName="Cue Owner", ToolTip="Bind this Sequence tag to the Actor that owns the optional Cinematic Cue component. Direct Play Cinematic nodes cannot use this role.")
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCinematicBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence Binding", meta=(ToolTip="Unique Sequencer Object Binding tag. Playback rejects ambiguous tags that match zero or multiple bindings."))
	FName BindingTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence Binding", meta=(ToolTip="Choose which runtime Actor is assigned to this tagged Sequence binding."))
	EGKitCinematicBindingRole Role = EGKitCinematicBindingRole::CurrentPawn;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence Binding", meta=(EditCondition="Role == EGKitCinematicBindingRole::ExplicitActor", EditConditionHides, ToolTip="Actor assigned to this tagged Sequence binding when Role is Explicit Actor."))
	TObjectPtr<AActor> ExplicitActor = nullptr;
};

UENUM(BlueprintType)
enum class EGKitCameraTrackingSource : uint8
{
	None UMETA(DisplayName="None", ToolTip="This tracking point has no source and stays at its resolved location."),
	Actor UMETA(DisplayName="Actor Transform", ToolTip="Read the Actor world position and rotation. This tracking component moves itself; it never moves or attaches to the target Actor."),
	Component UMETA(DisplayName="Component Transform", ToolTip="Read the Scene Component world position and rotation. This tracking component moves itself; it never changes the referenced component."),
	Socket UMETA(DisplayName="Socket Transform", ToolTip="Read the named socket world transform from the selected Scene Component. A missing socket falls back to the component transform."),
	WorldTransform UMETA(DisplayName="World Transform", ToolTip="Use the explicit world-space transform stored on this component.")
};

UENUM(BlueprintType)
enum class EGKitCameraRotationBinding : uint8
{
	WorldFixed UMETA(DisplayName="World Fixed", ToolTip="Use the source for position, but retain this tracking component's authored world rotation captured at BeginPlay/rebase. Useful for a fixed/isometric Anchor."),
	TargetYaw UMETA(DisplayName="Target Yaw", ToolTip="Use source position and yaw. Ignore source pitch and roll; apply Rotation Offset after extracting yaw."),
	TargetRotation UMETA(DisplayName="Target Rotation", ToolTip="Use source position and full rotation, including pitch and roll, then apply Rotation Offset."),
	CaptureOnAssign UMETA(DisplayName="Capture On Assign", ToolTip="Use source position and capture its rotation when the target is assigned/initialized. Keep that captured rotation while the source moves.")
};

UENUM(BlueprintType)
enum class EGKitCameraOffsetSpace : uint8
{
	World UMETA(DisplayName="World Axes", ToolTip="Apply Position Offset along fixed world axes before position damping, and compose Rotation Offset in world rotation order after the selected source rotation binding."),
	TargetLocal UMETA(DisplayName="Target Local", ToolTip="Rotate Position Offset by the selected source orientation before position damping, and compose Rotation Offset in that target-local rotation frame.")
};

UENUM(BlueprintType)
enum class EGKitCameraTargetAction : uint8
{
	Keep UMETA(ToolTip="Leave the source's existing target unchanged."),
	Set UMETA(ToolTip="Replace the target with the value below."),
	Clear UMETA(ToolTip="Remove the current target from this tracking point.")
};

UENUM(BlueprintType)
enum class EGKitCameraReturnMode : uint8
{
	Resume UMETA(DisplayName="Resume", ToolTip="Restore the previous rig's logical look, Orbit, Zoom and screen composition, then track its current targets."),
	Reinitialize UMETA(DisplayName="Reinitialize", ToolTip="Recalculate the previous rig's initial orientation and transient tracking state from the current Pawn, Controller and targets.")
};

UENUM(BlueprintType)
enum class EGKitCameraShotEndReason : uint8
{
	Completed UMETA(DisplayName="Completed", ToolTip="The visible active hold duration elapsed."),
	Stopped UMETA(DisplayName="Stopped", ToolTip="The owning Blueprint or component explicitly stopped this shot."),
	Interrupted UMETA(DisplayName="Interrupted", ToolTip="The source, camera, operator, or owning Director became invalid before normal completion.")
};

UENUM(BlueprintType)
enum class EGKitCinematicEndReason : uint8
{
	Finished UMETA(ToolTip="The Sequence reached its natural end."),
	Skipped UMETA(ToolTip="Skip applied the Sequence visual end state and ended the session."),
	Cancelled UMETA(ToolTip="Stop cancelled the session at its current playhead without committing gameplay outcome."),
	Interrupted UMETA(ToolTip="The Director, Sequence Actor, or required session source became invalid.")
};

/** Per-request logical control state captured by Camera Operator for Resume. */
struct FGKitCameraOperatorRuntimeState
{
	FRotator LogicalViewRotation = FRotator::ZeroRotator;
	FRotator ControlledCameraRotation = FRotator::ZeroRotator;
	FRotator AimRotation = FRotator::ZeroRotator;
	FRotator SpringArmRelativeRotation = FRotator::ZeroRotator;
	float ArmLength = -1.0f;
	FVector2D ScreenPosition = FVector2D(0.5, 0.5);
	FQuat ComposerRotation = FQuat::Identity;
	bool bHasLogicalRotation = false;
	bool bComposerInitialized = false;
	bool bValid = false;
};

UENUM(BlueprintType)
enum class EGKitCameraAimMode : uint8
{
	InheritAuthored UMETA(DisplayName="Use Authored Camera Rotation", ToolTip="Use the authored camera hierarchy orientation each Operator evaluation. Constraints Composer may adjust the final Camera Component orientation. This does not read or write Controller Control Rotation."),
	Controlled UMETA(DisplayName="Use Rig Look Input", ToolTip="Accept Look deltas on the Camera Operator. An Override SpringArm receives orbit rotation; without that arm the Operator writes Camera Component orientation. This does not write Controller Control Rotation."),
	LookAtFocus UMETA(DisplayName="Look At Tracked Aim Target", ToolTip="Use the Operator's separate Aim Target tracking component as the continuous aim direction. It does not position the Anchor or change Controller Control Rotation."),
	ControllerControlRotation UMETA(DisplayName="Read PlayerController ControlRotation", ToolTip="Read the owning local PlayerController Control Rotation as this rig's base orientation during evaluation. The Operator never writes this value back to the Controller.")
};

UENUM(BlueprintType)
enum class EGKitCameraControllerRotationSync : uint8
{
	None UMETA(ToolTip="CameraSync leaves Controller Control Rotation unchanged."),
	CameraToController UMETA(DisplayName="Camera To Controller", ToolTip="Copy the active Operator's final composed rotation to its local Controller. This does not rotate the Pawn or change movement settings.")
};

UENUM(BlueprintType)
enum class EGKitCameraInitialOrientationSource : uint8
{
	AuthoredWorld UMETA(DisplayName="Authored World Rotation", ToolTip="Read the Camera hierarchy world rotation captured when the Operator resolves or replaces its Camera reference. Used by InitializeForPawn/ReinitializeForPawn only, independent of Pawn yaw."),
	PawnYaw UMETA(DisplayName="Pawn Yaw", ToolTip="Read the Pawn Actor yaw passed to InitializeForPawn/ReinitializeForPawn and use it as the initial camera/orbit yaw. Pitch and roll are not copied."),
	ControlRotation UMETA(DisplayName="Controller Control Rotation", ToolTip="Initialize from the current Controller Control Rotation; fall back to authored orientation without a Controller. Read during Initialize/Reinitialize only."),
	TrackedTargetRotation UMETA(DisplayName="Resolved Anchor Rotation", ToolTip="Read the Anchor's current resolved world rotation when it has a valid target, then use it as the initial camera/orbit orientation during InitializeForPawn/ReinitializeForPawn."),
	PreserveView UMETA(DisplayName="Preserve Current View", ToolTip="Keep the Operator's current logical view rotation when InitializeForPawn/ReinitializeForPawn runs; this does not recapture the authored Camera transform.")
};

UENUM(BlueprintType)
enum class EGKitArmRotationMode : uint8
{
	Inherit UMETA(DisplayName="Inherit Attached Rotation", ToolTip="SpringArm keeps its authored relative rotation and applies its native parent/controller inheritance flags. Camera Operator does not write orbit rotation to this arm."),
	Override UMETA(DisplayName="Camera Operator Override", ToolTip="Camera Operator writes this SpringArm's relative orbit rotation from Look input when Camera Orientation Source is Use Rig Look Input. Native Pawn Control Rotation takes precedence. Anchor Rotation Binding is independent.")
};

/** One optional ViewTarget transition. A negative BlendTime inherits Director defaults; zero cuts. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraTransition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ClampMin="-1.0", Units="s", ToolTip="Negative uses the Camera Director default blend time. Zero switches instantly. A positive value blends for that duration."))
	float BlendTime = -1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ToolTip="Easing function used for the transition between camera sources."))
	TEnumAsByte<EViewTargetBlendFunction> BlendFunction = VTBlend_Cubic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ClampMin="0.0", ToolTip="Controls blend curvature for the selected blend function. Only used by blend functions that support an exponent."))
	float BlendExponent = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ToolTip="Keep the outgoing POV fixed at the moment the transition starts, even if its source continues moving."))
	bool bLockOutgoing = false;

	bool IsSpecified() const { return FMath::IsFinite(BlendTime) && BlendTime >= 0.0f; }
	FViewTargetTransitionParams ToTransitionParams() const
	{
		FViewTargetTransitionParams Result;
		Result.BlendTime = BlendTime;
		Result.BlendFunction = BlendFunction;
		Result.BlendExp = BlendExponent;
		Result.bLockOutgoing = bLockOutgoing;
		return Result;
	}
};

/** Rotation and position filtering used by one Camera Tracking component during EvaluateTracking. These settings read the selected source and move only the tracking component; they never change the source Actor or Component. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraTrackingSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Tracked Target Rotation Source", ToolTip="Choose which part of the selected Actor, Component, Socket, or World Transform rotation is used to resolve this tracking component's desired world rotation. The source position is tracked separately; this setting never rotates the source."))
	EGKitCameraRotationBinding RotationBinding = EGKitCameraRotationBinding::TargetYaw;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Offset Coordinate Space", ToolTip="Choose how both offsets are composed: Position Offset uses world or target-local axes before position damping; Rotation Offset is composed in world or target-local rotation order after Rotation Binding."))
	EGKitCameraOffsetSpace OffsetSpace = EGKitCameraOffsetSpace::TargetLocal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Tracked Position Offset", Units="cm", ToolTip="Add this offset to the selected source world position, in the coordinate space above, before this tracking component applies position damping. It does not move the source."))
	FVector PositionOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Tracked Rotation Offset", Units="deg", ToolTip="Compose this rotation after the selected source rotation binding, using Offset Coordinate Space for the rotation frame. It changes this tracking component's desired/resolved rotation during evaluation, not the source component's rotation."))
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Position Damping Speed", ClampMin="0.0", ToolTip="How quickly this tracking component's resolved world position approaches its desired position during EvaluateTracking. Zero disables position smoothing."))
	float PositionDampingSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Rotation Damping Speed", ClampMin="0.0", ToolTip="How quickly this tracking component's resolved world rotation approaches its desired rotation during EvaluateTracking. Zero disables rotation smoothing."))
	float RotationDampingSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Velocity Look Ahead Seconds", ClampMin="0.0", Units="s", ToolTip="Predict the selected target position using its velocity over this many seconds before damping. The result is clamped by Maximum Look Ahead Distance."))
	float VelocityLookAheadSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Maximum Look Ahead Distance", ClampMin="0.0", Units="cm", ToolTip="Maximum world-space distance velocity prediction may offset this tracking component's desired position."))
	float MaximumLookAheadDistance = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Look Ahead Damping Speed", ClampMin="0.0", ToolTip="Smooth the velocity look-ahead offset during tracking evaluation. Zero applies the prediction immediately."))
	float LookAheadDampingSpeed = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tracking", meta=(DisplayName="Look Ahead Stop Return Duration", ClampMin="0.0", Units="s", ToolTip="Time for this tracking component to return its velocity look-ahead offset to zero after the target stops."))
	float StopReturnDuration = 0.35f;
};

/** Explicit target value used by authored tracking components and request-time target changes. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraTarget
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Target", meta=(ToolTip="Actor whose transform supplies the tracking point when the source is Actor."))
	TObjectPtr<AActor> Actor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Target", meta=(ToolTip="Scene component whose world transform supplies the tracking point when the source is Component or Socket."))
	TObjectPtr<USceneComponent> Component = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Target", meta=(ToolTip="Optional socket name used when the selected component exposes that socket."))
	FName Socket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Target", meta=(ToolTip="Use World Transform instead of resolving an Actor or Component."))
	bool bUseWorldTransform = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Target", meta=(EditCondition="bUseWorldTransform", EditConditionHides, ToolTip="Explicit world transform used by the tracking point."))
	FTransform WorldTransform = FTransform::Identity;

	bool IsValidTarget() const
	{
		return bUseWorldTransform ? !WorldTransform.ContainsNaN()
			: (IsValid(Component) || IsValid(Actor));
	}
};

/** Sparse request-time changes. Keep preserves the underlying request; Clear removes its target. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraActivation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Activation", meta=(ToolTip="Keep, replace, or clear the active rig's Anchor target."))
	EGKitCameraTargetAction AnchorAction = EGKitCameraTargetAction::Keep;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Activation", meta=(DisplayName="Anchor Target", EditCondition="AnchorAction == EGKitCameraTargetAction::Set", EditConditionHides, ToolTip="The Actor, Component, Socket or World Transform used to position the active rig."))
	FGKitCameraTarget Anchor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Activation", meta=(DisplayName="Aim Target Action", ToolTip="Keep, replace, or clear the active rig's separate Aim Target."))
	EGKitCameraTargetAction FocusAction = EGKitCameraTargetAction::Keep;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Activation", meta=(DisplayName="Aim Target", EditCondition="FocusAction == EGKitCameraTargetAction::Set", EditConditionHides, ToolTip="The separate world-space point the camera should look toward or keep inside the Composer's screen zones."))
	FGKitCameraTarget Focus;

};

/** One authored short-lived camera request using the Director's existing request stack. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCameraShotOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Use an existing camera source Actor. Leave empty when using Rig Class."))
	TObjectPtr<AActor> CameraSource = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Optional Camera Component on Camera Source. Leave empty to resolve the source's authored Operator camera."))
	TObjectPtr<UCameraComponent> CameraComponent = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Spawn a temporary camera rig when no existing Camera Source is selected."))
	TSubclassOf<AActor> RigClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Transition into this shot using the Camera Director's normal ViewTarget blend."))
	FGKitCameraTransition EntryTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(EditCondition="!bHoldUntilReleased", EditConditionHides, ClampMin="0.01", Units="s", ToolTip="Positive duration before this shot releases automatically. Used only when Hold Until Released is disabled."))
	float HoldDuration = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Keep this shot active until Stop Camera Shot or Release Camera is called."))
	bool bHoldUntilReleased = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Transition back to the request underneath this shot when it ends."))
	FGKitCameraTransition ExitTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Resume restores this request's logical view state while following current target locations. Reinitialize calculates a new initial state from the current Pawn, Controller and targets."))
	EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Shot", meta=(ToolTip="Optional Keep/Set/Clear changes to the selected rig's Anchor and Aim Target."))
	FGKitCameraActivation Activation;
};

/** Direct designer-authored Level Sequence playback options. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCinematicOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Source", meta=(ToolTip="Sequence asset to instantiate for this session. Use either this asset or Existing Sequence Actor, not both."))
	TObjectPtr<ULevelSequence> SequenceAsset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Source", meta=(ToolTip="Placed LevelSequenceActor to play. Use either this Actor or Sequence Asset, not both."))
	TObjectPtr<ALevelSequenceActor> ExistingSequenceActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Playback", meta=(ToolTip="Start at the first frame for each session. When disabled, playback starts at the actor's current cursor."))
	bool bStartFromBeginning = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Playback", meta=(ToolTip="Allow Skip to apply the Sequence visual end state. This does not guarantee every intermediate gameplay event executes."))
	bool bAllowSkip = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Return", meta=(ToolTip="Resume restores logical rig state while tracking current targets; Reinitialize recalculates from current Pawn, Controller and targets."))
	EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Return", meta=(ToolTip="Transition back to the Director's underlying request. Sequence entry is a Camera Cut because Camera Cuts can take over ViewTarget."))
	FGKitCameraTransition ExitTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Bindings", meta=(ToolTip="Optional runtime role assignments. Tags must be unique and identify exactly one Sequencer Object Binding."))
	TArray<FGKitCinematicBinding> RuntimeBindings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic|Gameplay", meta=(ToolTip="Broadcast one explicit gameplay commit before completion only for Finished or Skipped. Stop and interruption never commit."))
	bool bCommitGameplayOutcomeOnFinishedOrSkipped = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCinematicSessionEnded, FGuid, SessionHandle, EGKitCinematicEndReason, Reason);
