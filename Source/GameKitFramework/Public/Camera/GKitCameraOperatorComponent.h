#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Camera/GKitCameraTypes.h"
#include "Input/GKitInputReceiver.h"
#include "GKitCameraOperatorComponent.generated.h"

class APawn;
class APlayerController;
class UCameraComponent;
class UGKitCameraConstraintsComposerComponent;
class UGKitCameraTrackingComponent;
class UGKitSpringArmComponent;

/** Evaluates one authored camera composition: tracked Anchor/Aim, optional SpringArm, rotation source, and optional Composer. The Director owns view selection and request lifetime; standalone Operators evaluate themselves when Auto Evaluate is enabled. */
UCLASS(ClassGroup=Camera, BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent, DisplayName="Camera Operator", ToolTip="Evaluates one camera rig's Damped Tracks, Spring Arm, rotation source, and optional Composer. It does not choose or activate a ViewTarget."))
class GAMEKITFRAMEWORK_API UGKitCameraOperatorComponent : public UActorComponent, public IGKitInputReceiver
{
	GENERATED_BODY()

public:
	UGKitCameraOperatorComponent();
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	bool ResolveReferences();
	void InitializeForPawn(APawn* Pawn, APlayerController* Controller, bool bSnap = true);
	void ReinitializeForPawn(APawn* Pawn, APlayerController* Controller);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(ToolTip="Set the optional local PlayerController read by Controller Control Rotation. Evaluation never writes to Control Rotation."))
	void SetOwningController(APlayerController* Controller);
	FGKitCameraOperatorRuntimeState CaptureRuntimeState() const;
	void ResumeRuntimeState(const FGKitCameraOperatorRuntimeState& State);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(ToolTip="Evaluate the authored rig once. Director-controlled rigs are evaluated only by their Director."))
	void Evaluate(float DeltaTime, bool bForceSnap = false);
	bool ApplyActivation(const FGKitCameraActivation& Activation, bool bSnap = false);
	FGKitCameraActivation CaptureActivation() const;
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(ToolTip="Apply one angular Look delta in degrees. The Input Router already applies sensitivity, inversion and gamepad frame DeltaTime. Accepted by Controlled, or by Look At Tracked Aim Target while this rig uses SpringArm Override orbit; other orientation sources ignore manual Look."))
	void AddLookInput(FVector2D DeltaDegrees);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(ToolTip="Apply one normalized Zoom axis value to this rig's SpringArm."))
	void AddZoomInput(float Axis);
	virtual void ReceiveLook_Implementation(FVector2D DeltaDegrees) override;
	virtual void ReceiveZoom_Implementation(float Axis) override;
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator|Target", meta=(ToolTip="Set this rig's position/follow Anchor target. This does not change ViewTarget."))
	bool SetAnchorTarget(const FGKitCameraTarget& Target, bool bSnap = false);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator|Target", meta=(ToolTip="Set this rig's separate Aim Target for Look At Aim Target or screen-space composition. This does not move the Anchor."))
	bool SetAimTarget(const FGKitCameraTarget& Target, bool bSnap = false);
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator|Target", meta=(ToolTip="Set this rig's Aim Target to a world-space point."))
	bool SetAimWorldPoint(FVector WorldPoint, bool bSnap = false);
	void SetLogicalViewRotation(FRotator Rotation, bool bSnap = true);
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FRotator GetLogicalLookRotation() const;
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	FRotator GetFinalCameraRotation() const { return FinalCameraRotation; }
	void SetDirectorEvaluationEnabled(bool bEnabled, bool bSuppressDebugWhenReleased = false);
	void AcquireSpringArmEvaluationOwnership(UGKitSpringArmComponent* ExpectedArm);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	UCameraComponent* GetCamera() const { return Camera.Get(); }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	UGKitCameraTrackingComponent* GetAnchor() const { return Anchor.Get(); }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	UGKitCameraTrackingComponent* GetAimTarget() const { return Focus.Get(); }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	UGKitSpringArmComponent* GetSpringArm() const { return SpringArm.Get(); }
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator")
	UGKitCameraConstraintsComposerComponent* GetConstraintsComposer() const { return ConstraintsComposer.Get(); }
	EGKitCameraAimMode GetAimMode() const { return AimMode; }
	bool IsCameraReferenceRecoveryPending() const
	{
		return bCameraReferenceRecoveryPending && GFrameCounter <= CameraReferenceRecoveryExpiresFrame;
	}
	bool UsesControllerRotation() const;
	bool UsesNativePawnControlRotationArm() const;
	bool UsesNativePawnControlRotationCamera() const;
	bool UsesOperatorArmOrbit() const;
	void SetCollisionIgnoredActor(AActor* Actor);
	void ResetTransientState();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitCameraTrackingComponent", DisplayName="Anchor", ToolTip="Optional world-space DampedTrack used to follow a Pawn, Actor, Component, Socket, or World Transform."))
	FComponentReference AnchorReference;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitCameraTrackingComponent", DisplayName="Aim Target", ToolTip="Optional tracking point that the Camera looks toward in Look At Aim Target mode, or keeps inside the Composer's screen zones. It is separate from Anchor, which positions the rig."))
	FComponentReference FocusReference;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitSpringArmComponent", DisplayName="Spring Arm", ToolTip="Optional arm that moves the Camera around the Anchor and can provide collision and zoom."))
	FComponentReference SpringArmReference;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.CameraComponent", DisplayName="Camera", ToolTip="Required. Select the camera component whose POV this rig provides."))
	FComponentReference CameraReference;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera|Components", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitCameraConstraintsComposerComponent", DisplayName="Constraints Composer", ToolTip="Optional screen-space framing correction. Requires an Aim Target tracking component."))
	FComponentReference ConstraintsComposerReference;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Rotation", meta=(DisplayName="Camera Orientation Source", ToolTip="Choose the base rotation the Operator reads on every camera evaluation: authored hierarchy, rig Look input, the separate Aim Target, or PlayerController ControlRotation. This is distinct from Initial Camera Orientation, which is read only during initialization."))
	EGKitCameraAimMode AimMode = EGKitCameraAimMode::InheritAuthored;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Rotation", meta=(DisplayName="Initial Camera Orientation (Initialize / Reinitialize Only)", AdvancedDisplay, ToolTip="Select the world rotation source read by Operator InitializeForPawn/ReinitializeForPawn: authored Camera world rotation, current Pawn yaw, Controller ControlRotation, resolved Anchor rotation, or preserved logical view. It does not select the continuous Camera Orientation Source. Resume restores saved logical state without rereading this source."))
	EGKitCameraInitialOrientationSource InitialOrientationSource = EGKitCameraInitialOrientationSource::ControlRotation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Rotation", meta=(AdvancedDisplay, ToolTip="When explicitly enabled, align the local Controller's Control Rotation once to the selected initial orientation during Reinitialize. Disabled by default; ordinary activation, Resume and evaluation never write to the Controller."))
	bool bAlignControlRotationOnReinitialize = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Behavior", meta=(DisplayName="Auto Evaluate", ToolTip="Evaluate this rig from its component tick when no Camera Director owns its evaluation. Enabled by default for standalone rigs."))
	bool bAutoEvaluate = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Behavior", meta=(DisplayName="Aim Damping Speed", EditCondition="AimMode == EGKitCameraAimMode::LookAtFocus", EditConditionHides, ClampMin="0.0", ToolTip="Angular response speed used by this Operator's evaluation when Camera Orientation Source is Look At Tracked Aim Target. Zero turns the Camera immediately."))
	float AimDampingSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Behavior", meta=(DisplayName="Zoom Distance per Input Unit (cm)", ClampMin="0.0", Units="cm", ToolTip="Change SpringArm Target Arm Length by this many centimeters for each normalized Zoom input unit. This value is unused when the rig has no SpringArm."))
	float ZoomUnitsPerInput = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Rig", ToolTip="Draw a compact marker and short orientation arrow at the final Camera Component. This does not draw Anchor, Aim Target, Spring Arm, Controller, Composer, or Director diagnostics."))
	bool bDrawDebug = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Anchor", ToolTip="Draw this rig's Anchor source, desired and damped world transforms for one frame. This is visual diagnostics only and does not change tracking or collision."))
	bool bDrawAnchorDebug = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Aim", ToolTip="Draw the separate Aim Target tracking samples and a short camera-to-aim direction. Long world distances are capped; the full target is not connected with an unbounded line."))
	bool bDrawAimDebug = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Spring Arm", ToolTip="Draw the Spring Arm pivot and its unobstructed and collision-resolved camera endpoints. Connector lines are length-capped and this display does not change arm evaluation."))
	bool bDrawSpringArmDebug = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Controller", ToolTip="Draw a short arrow for the owning PlayerController Control Rotation at the camera. This reads Control Rotation and never writes it."))
	bool bDrawControllerDebug = false;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Debug", meta=(DisplayName="Set Camera Debug Layers", ToolTip="Set the existing rig, Anchor, Aim, Spring Arm, Controller and Composer debug flags at runtime without editing Details or reconstructing Blueprint components. Display only; camera evaluation and requests are unchanged."))
	void SetDebugLayers(UPARAM(DisplayName="Draw Rig") bool bDrawRig,
		UPARAM(DisplayName="Draw Anchor") bool bDrawAnchor,
		UPARAM(DisplayName="Draw Aim") bool bDrawAim,
		UPARAM(DisplayName="Draw Spring Arm") bool bDrawSpringArm,
		UPARAM(DisplayName="Draw Controller") bool bDrawController,
		UPARAM(DisplayName="Draw Composer") bool bDrawComposer);

private:
	bool HasDebugLayersEnabled() const;
	void ApplyTarget(UGKitCameraTrackingComponent* Track, EGKitCameraTargetAction Action,
		const FGKitCameraTarget& Target, bool bSnap);
	FGKitCameraTarget CaptureTarget(const UGKitCameraTrackingComponent* Track,
		EGKitCameraTargetAction& OutAction) const;
	FQuat ResolveBaseAim(const FVector& CameraLocation, float DeltaTime, bool bSnap);
	FQuat GetAuthoredCameraWorldRotation() const;
	void SetSpringArmRotationTarget(const FRotator& Rotation, bool bSnap);
	void UpdateSpringArmRotation(float DeltaTime, bool bSnap);
	void DrawDebugRig() const;

	UPROPERTY(Transient) TWeakObjectPtr<UGKitCameraTrackingComponent> Anchor;
	UPROPERTY(Transient) TWeakObjectPtr<UGKitCameraTrackingComponent> Focus;
	UPROPERTY(Transient) TWeakObjectPtr<UGKitSpringArmComponent> SpringArm;
	UPROPERTY(Transient) TWeakObjectPtr<UCameraComponent> Camera;
	UPROPERTY(Transient) TWeakObjectPtr<UGKitCameraConstraintsComposerComponent> ConstraintsComposer;
	UPROPERTY(Transient) TWeakObjectPtr<APlayerController> OwningController;

	struct FResolvedComponentReference
	{
		FComponentReference Definition;
		TWeakObjectPtr<UActorComponent> Component;
		bool bCaptured = false;
		bool bHasConfiguredReference = false;
		bool bWarnedUnresolved = false;

		static bool HasConfiguredReference(const FComponentReference& Reference)
		{
			return Reference.ComponentProperty != NAME_None || !Reference.PathToComponent.IsEmpty()
				|| Reference.OverrideComponent.IsValid() || Reference.OverrideComponent.IsStale()
				|| Reference.OtherActor.IsValid() || Reference.OtherActor.IsStale();
		}

		bool IsCurrent(const FComponentReference& CurrentDefinition, const AActor* ExpectedOwner) const
		{
			if (!bCaptured || !(Definition == CurrentDefinition)) return false;
			if (!bHasConfiguredReference) return !Component.IsValid();
			return Component.IsValid() && Component->GetOwner() == ExpectedOwner;
		}

		void ResetWarningForDefinitionChange(const FComponentReference& CurrentDefinition)
		{
			if (!bCaptured || !(Definition == CurrentDefinition)) bWarnedUnresolved = false;
		}

		void Capture(const FComponentReference& NewDefinition, UActorComponent* NewComponent)
		{
			if (!bCaptured || !(Definition == NewDefinition)) bWarnedUnresolved = false;
			Definition = NewDefinition;
			Component = NewComponent;
			bCaptured = true;
			bHasConfiguredReference = HasConfiguredReference(NewDefinition);
		}
	};
	FResolvedComponentReference AnchorReferenceCache;
	FResolvedComponentReference FocusReferenceCache;
	FResolvedComponentReference SpringArmReferenceCache;
	FResolvedComponentReference CameraReferenceCache;
	FResolvedComponentReference ComposerReferenceCache;

	FRotator LogicalViewRotation = FRotator::ZeroRotator;
	FRotator ControlledCameraRotation = FRotator::ZeroRotator;
	FRotator AimRotation = FRotator::ZeroRotator;
	FRotator FinalCameraRotation = FRotator::ZeroRotator;
	FRotator DesiredSpringArmRelativeRotation = FRotator::ZeroRotator;
	FTransform AuthoredCameraRelativeTransform = FTransform::Identity;
	FQuat AuthoredCameraWorldRotation = FQuat::Identity;
	float DesiredArmLength = -1.0f;
	uint64 LastEvaluatedFrame = MAX_uint64;
	bool bHasLogicalRotation = false;
	bool bHasDesiredSpringArmRelativeRotation = false;
	bool bSnapPending = true;
	bool bReferencesResolved = false;
	bool bReferenceCacheInitialized = false;
	bool bWarnedMissingCameraReference = false;
	bool bHadResolvedCameraReference = false;
	bool bCameraReferenceRecoveryPending = false;
	uint64 CameraReferenceRecoveryExpiresFrame = 0;
	bool bDirectorEvaluationOwned = false;
	bool bTickEnabledBeforeDirectorOwnership = false;
	bool bOwningControllerExplicit = false;
	bool bOwnsSpringArmTick = false;
	bool bSpringArmTickEnabledBeforeOwnership = false;
	bool bAuthoredCameraCaptured = false;
	bool bWarnedComposerMissingFocus = false;
	bool bWarnedComposerFocusWithoutSource = false;
	bool bWarnedLookAtWithoutFocus = false;
	bool bWarnedMissingController = false;
	bool bWarnedExternalPawnControlRotation = false;
	bool bWarnedNativeArmConflict = false;
	bool bWarnedNativeCameraRotationSource = false;
	bool bWarnedNativeCameraComposerConflict = false;
	TWeakObjectPtr<UGKitSpringArmComponent> EvaluationOwnedArm;
	void ReleaseSpringArmEvaluationOwnership();
};
