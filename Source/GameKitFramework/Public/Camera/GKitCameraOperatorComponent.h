#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraOperatorComponent.generated.h"

class UCameraComponent;
class USceneComponent;
class UGKitCameraTrackingComponent;
class UGKitSpringArmComponent;
class UGKitTargetCameraSpringArmComponent;

/** Owns modes, runtime blending and one ordered evaluation of an authored camera composition. */
UCLASS(ClassGroup=Camera, BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent, DisplayName="Camera Operator"))
class GAMEKITFRAMEWORK_API UGKitCameraOperatorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraOperatorComponent();

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	bool SetActiveProfile(FName ModeId, float BlendTime = 0.35f);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FName GetActiveProfile() const { return ActiveProfileId; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FName GetDefaultModeId() const { return DefaultModeId; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	EGKitCameraControlPolicy GetPawnRotationIntent() const;

	/** Logical view rotation sync policy selected by the active mode (or rig default before initialization). */
	EGKitCameraControlRotationSyncPolicy GetControlRotationSyncPolicy() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FGKitCameraPawnRotationPolicy GetPawnRotationPolicy() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	float GetPawnRotationInterpolationSpeed() const { return CurrentSettings.PawnRotationInterpolationSpeed; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	bool IsControlPolicyEnabled() const;

	/** Requested policy takes effect immediately while camera framing profiles blend. */
	EGKitCameraControlPolicy GetRequestedPawnRotationIntent() const;
	FGKitCameraPawnRotationPolicy GetRequestedPawnRotationPolicy() const;
	float GetRequestedPawnRotationInterpolationSpeed() const;
	bool IsRequestedControlPolicyEnabled() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	TArray<FName> GetAvailableModeIds() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FRotator GetViewRotation() const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	bool SetTrackingSource(EGKitCameraTrackingSlot Slot, AActor* TargetActor, USceneComponent* TargetComponent,
		FName Socket, FVector WorldPoint, bool bSnap = true);
	void SetFollowTarget(AActor* NewTarget, AActor* PreviousTarget, bool bSnap);

	/** Input must already be scaled to degrees by the existing Director/InputRouter route. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	void AddLookInput(FVector2D DeltaDegrees);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	void AddZoomInput(float Axis);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator")
	void SnapEvaluation();

	/** Captures live component-authored baseline values. Modes then override only selected groups. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="GKit Camera|Modes", meta=(DisplayName="Refresh Rig Defaults", ToolTip="Re-captures the authored Tracking, SpringArm and Camera component settings used as the baseline for every mode."))
	void RefreshRigDefaults();

	/** Called by the Camera Director before POV evaluation. The component never ticks independently. */
	void Evaluate(float DeltaTime, bool bForceSnap = false);

	bool ResolveReferences();
	UGKitCameraTrackingComponent* GetCameraAnchor() const { return CameraAnchor.Get(); }
	UGKitCameraTrackingComponent* GetAimTarget() const { return AimTarget.Get(); }
	UGKitSpringArmComponent* GetSpringArm() const { return SpringArm.Get(); }
	UGKitTargetCameraSpringArmComponent* GetCameraBoom() const;
	UCameraComponent* GetCamera() const { return Camera.Get(); }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitCameraTrackingComponent", DisplayName="Camera Anchor Reference", ToolTip="Select the authored Anchor component from this rig's component hierarchy."))
	FComponentReference CameraAnchorComponentReference;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitCameraTrackingComponent", DisplayName="Aim Target Reference", ToolTip="Select the independent sibling Aim Target component from this rig's component hierarchy."))
	FComponentReference AimTargetComponentReference;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitSpringArmComponent", DisplayName="Spring Arm Reference", ToolTip="Select the GKit Spring Arm attached below the Camera Anchor."))
	FComponentReference SpringArmComponentReference;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.CameraComponent", DisplayName="Camera Reference", ToolTip="Select the Camera attached below the Spring Arm."))
	FComponentReference CameraComponentReference;

	/** Legacy serialized component-template references. Kept only to load existing rig Blueprint defaults. */
	UPROPERTY()
	TObjectPtr<UGKitCameraTrackingComponent> CameraAnchorReference = nullptr;
	UPROPERTY()
	TObjectPtr<UGKitCameraTrackingComponent> AimTargetReference = nullptr;
	UPROPERTY()
	TObjectPtr<UGKitSpringArmComponent> SpringArmReference = nullptr;
	/** Preserves references serialized by older rig Blueprints. */
	UPROPERTY()
	TObjectPtr<UGKitTargetCameraSpringArmComponent> CameraBoomReference = nullptr;

	UPROPERTY()
	TObjectPtr<UCameraComponent> CameraReference = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(TitleProperty="ModeId"))
	TArray<FGKitCameraOperatorProfile> Profiles;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(GetOptions="GetAvailableModeOptions", DisplayName="Default Mode", ToolTip="Required initial mode for this rig. It must match an entry in Modes."))
	FName DefaultModeId = TEXT("Exploration");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Default Aim Mode"))
	EGKitCameraAimMode DefaultAimMode = EGKitCameraAimMode::Inherit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Use Aim Target"))
	bool bDefaultUseAimTarget = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Default Input Routing"))
	EGKitCameraInputRouting DefaultInputRouting = EGKitCameraInputRouting::SpringArm;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Default Control Rotation Sync Policy", ToolTip="Camera Look writes the Operator's logical view rotation to the owning PlayerController. Preserve leaves Controller ControlRotation unchanged."))
	EGKitCameraControlRotationSyncPolicy DefaultControlRotationSyncPolicy = EGKitCameraControlRotationSyncPolicy::CameraLook;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(GetOptions="GetAvailablePawnRotationPolicyOptions", DisplayName="Default Pawn Rotation Policy", ToolTip="Select a policy authored in Pawn Rotation Policies below."))
	FName DefaultPawnRotationPolicyId = TEXT("Independent");
	/** Kept under the original serialized property name for existing rig Blueprint defaults. */
	UPROPERTY()
	EGKitCameraControlPolicy DefaultPawnRotationIntent = EGKitCameraControlPolicy::FreeLook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(TitleProperty="ID", DisplayName="Pawn Rotation Policies"))
	TArray<FGKitCameraPawnRotationPolicy> PawnRotationPolicies;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(ClampMin="0.0", DisplayName="Default Pawn Rotation Interpolation Speed", ToolTip="Baseline CharacterMovement yaw turn scaling used unless a Camera Mode overrides it. Direct Use Controller Rotation Yaw bypasses this interpolation."))
	float DefaultPawnRotationInterpolationSpeed = 8.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Camera Aim Damping", EditCondition="DefaultAimMode == EGKitCameraAimMode::LookAt", EditConditionHides, ClampMin="0.0"))
	float DefaultCameraAimDampingSpeed = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(DisplayName="Preserve Aim Roll", EditCondition="DefaultAimMode == EGKitCameraAimMode::LookAt", EditConditionHides))
	bool bDefaultPreserveAimRoll = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Modes", meta=(ClampMin="0.0", Units="cm", AdvancedDisplay))
	float ZoomUnitsPerInput = 120.0f;

private:
	virtual void BeginPlay() override;
	const FGKitCameraOperatorProfile* FindProfile(FName ModeId) const;
	UFUNCTION()
	TArray<FString> GetAvailableModeOptions() const;
	UFUNCTION()
	TArray<FString> GetAvailablePawnRotationPolicyOptions() const;
	const FGKitCameraPawnRotationPolicy* FindPawnRotationPolicy(FName PolicyId) const;
	static FGKitCameraPawnRotationPolicy MakeLegacyPawnRotationPolicy(EGKitCameraControlPolicy LegacyPolicy);
	FGKitCameraOperatorSettings ResolveProfile(const FGKitCameraOperatorProfile& Profile) const;
	void CaptureAuthoredState();
	void ApplyProfile(float DeltaTime, bool bForceSnap);
	void ApplyTrackingAndBoom(float DeltaTime, bool bForceSnap);
	void ApplyCamera(float DeltaTime, bool bForceSnap);
	static FGKitCameraOperatorSettings BlendSettings(const FGKitCameraOperatorSettings& A,
		const FGKitCameraOperatorSettings& B, float Alpha);

	UPROPERTY(Transient)
	TWeakObjectPtr<UGKitCameraTrackingComponent> CameraAnchor;
	UPROPERTY(Transient)
	TWeakObjectPtr<UGKitCameraTrackingComponent> AimTarget;
	UPROPERTY(Transient)
	TWeakObjectPtr<UGKitSpringArmComponent> SpringArm;
	UPROPERTY(Transient)
	TWeakObjectPtr<UCameraComponent> Camera;

	FGKitCameraOperatorSettings RigDefaults;
	FGKitCameraOperatorSettings CurrentSettings;
	FGKitCameraOperatorSettings TransitionStartSettings;
	FGKitCameraOperatorSettings TargetSettings;
	FTransform AuthoredBoomRelativeTransform = FTransform::Identity;
	FTransform AuthoredCameraRelativeTransform = FTransform::Identity;
	FRotator CurrentOrbitRotation = FRotator::ZeroRotator;
	FRotator CurrentControlledCameraRotation = FRotator::ZeroRotator;
	FRotator CameraAimTransitionStart = FRotator::ZeroRotator;
	FName ActiveProfileId = NAME_None;
	float ProfileBlendTime = 0.0f;
	float ProfileBlendElapsed = 0.0f;
	float ZoomOffset = 0.0f;
	uint64 LastEvaluatedFrame = MAX_uint64;
	bool bReferencesResolved = false;
	bool bDefaultsCaptured = false;
	bool bProfileInitialized = false;
	bool bSnapPending = true;
	bool bArmRestoreInProgress = false;
	bool bCameraRestoreInProgress = false;
	bool bAuthoredBoomUsePawnControlRotation = false;
	bool bAuthoredBoomInheritPitch = true;
	bool bAuthoredBoomInheritYaw = true;
	bool bAuthoredBoomInheritRoll = true;
};
