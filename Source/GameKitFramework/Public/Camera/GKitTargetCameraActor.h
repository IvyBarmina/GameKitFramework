#pragma once

#include "CoreMinimal.h"
#include "Camera/GKitCameraTypes.h"
#include "Camera/GKitSpringArmComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Actor.h"
#include "GKitTargetCameraActor.generated.h"

class UCameraComponent;
class USceneComponent;

/** Deprecated class path retained so existing project and plugin Blueprints can load. */
UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent, DisplayName="GKit Spring Arm (Legacy)"))
class GAMEKITFRAMEWORK_API UGKitTargetCameraSpringArmComponent : public UGKitSpringArmComponent
{
	GENERATED_BODY()

public:
	UGKitTargetCameraSpringArmComponent(const FObjectInitializer& ObjectInitializer);
};

/** Blueprint-composed camera that orbits an explicit Actor target or follows a possessed Pawn. */
UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitTargetCameraActor : public AActor
{
	GENERATED_BODY()

public:
	AGKitTargetCameraActor(const FObjectInitializer& ObjectInitializer);

	/** Assigns the pivot/follow target. A null or foreign-world target clears the current target. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	virtual void SetTarget(AActor* NewTarget, bool bSnap = true);
	/** Rebinds to a target while keeping the current camera POV and recalculating runtime boom offset. */
	void SetTargetFromAuthoredCamera(AActor* NewTarget);
	/** Uses a fixed world-space pivot while preserving the rig's authored camera and boom offsets. */
	void SetOrbitPivotLocation(const FVector& WorldLocation);
	/** Uses a target-owned scene component as the tracked pivot. A null component falls back to actor location plus TargetPivotOffset. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Pivot")
	bool SetTargetPivotComponent(USceneComponent* PivotComponent);
	/** Applies an absolute zoom distance within this rig's authored limits. */
	void SetZoomDistance(float ArmLength);
	/** Copies runtime framing and boom values into another instance of the same authored rig class. */
	void CopyRuntimeCameraSetupFrom(const AGKitTargetCameraActor* Source);
	/** Uses the actor's current location as a fixed pivot when no target Actor is supplied. */
	void SetOrbitPivotToCurrentLocation();

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	AActor* GetTarget() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	bool HasValidTarget() const;

	/** Applies one input sample; X is yaw and Y is pitch. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	virtual void AddOrbitInput(FVector2D Input);

	/** Applies one zoom input sample; positive input moves the camera closer. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	virtual void AddZoomInput(float Input);

	/** Moves the boom immediately to the current target and clears its accumulated lag. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	virtual void SnapToTarget();

	/** Synchronizes the actor transform and advances the spring arm before camera POV evaluation. */
	virtual void PrepareCameraSource(float DeltaTime);
	void UpdateCameraSource(float DeltaTime);
	/** Smoothly changes the authored distance without resetting spring-arm damping. */
	void SetDesiredArmLengthSmooth(float ArmLength);
	/** Applies a world look rotation while rebasing orbit yaw so input remains continuous. */
	void SetCameraRotation(const FRotator& Rotation, bool bSnap = false);

	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	UGKitSpringArmComponent* GetSpringArm() const { return CameraBoom; }
	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	UCameraComponent* GetAuthoredCameraComponent() const { return AuthoredCameraComponent; }
	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	FRotator GetCameraRotation() const { return OrbitRotation; }
	FRotator GetInitialCameraRotation() const { return InitialCameraRotation; }

protected:
	void SetPitchLimits(float Minimum, float Maximum);
	FVector GetTargetPivotLocation(const AActor* Target) const;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UnbindTarget();
	void HandleTargetTransformUpdated(USceneComponent* UpdatedComponent, EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport);
	UFUNCTION()
	void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UGKitSpringArmComponent> CameraBoom;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> AuthoredCameraComponent;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="deg/s"))
	float YawDegreesPerSecond = 180.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="deg/s"))
	float PitchDegreesPerSecond = 120.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float MinimumPitch = -80.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float MaximumPitch = 20.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="-360.0", ClampMax="0.0", Units="deg"))
	float MinimumYawOffset = -180.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", ClampMax="360.0", Units="deg"))
	float MaximumYawOffset = 180.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float ZoomUnitsPerInput = 120.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float MinimumArmLength = 150.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Orbit", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float MaximumArmLength = 1800.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Follow", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="s"))
	float VelocityLookAheadSeconds = 0.0f;

	UPROPERTY(EditAnywhere, Category="Camera|Follow", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float MaximumLookAheadDistance = 250.0f;

	/** How quickly the look-ahead offset follows velocity changes. Lower values soften direction reversals. */
	UPROPERTY(EditAnywhere, Category="Camera|Follow", meta=(AllowPrivateAccess="true", ClampMin="0.0"))
	float LookAheadLagSpeed = 2.0f;

	/** X is normalized zoom (0=MinimumArmLength, 1=MaximumArmLength); Y scales MaximumLookAheadDistance. */
	UPROPERTY(EditAnywhere, Category="Camera|Follow|Look Ahead", meta=(AllowPrivateAccess="true"))
	FRuntimeFloatCurve LookAheadByZoomCurve;

	/** Duration of the eased return to the actor when velocity look-ahead stops. */
	UPROPERTY(EditAnywhere, Category="Camera|Follow|Look Ahead", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="s"))
	float LookAheadStopDuration = 0.35f;

	/** Optional curve: X is normalized stop time, Y is blend progress from the current offset to zero. Empty uses SmoothStep. */
	UPROPERTY(EditAnywhere, Category="Camera|Follow|Look Ahead", meta=(AllowPrivateAccess="true"))
	FRuntimeFloatCurve LookAheadStopCurve;

	UPROPERTY(EditAnywhere, Category="Camera", meta=(AllowPrivateAccess="true"))
	FRotator InitialCameraRotation = FRotator(-45.0f, -45.0f, 0.0f);

	/** Target-relative pivot offset. Used when no target component is assigned. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Pivot", meta=(AllowPrivateAccess="true", Units="cm"))
	FVector TargetPivotOffset = FVector::ZeroVector;

	TWeakObjectPtr<AActor> TargetActor;
	TWeakObjectPtr<USceneComponent> TargetPivotComponent;
	TWeakObjectPtr<USceneComponent> BoundTargetRoot;
	FVector StaticPivotLocation = FVector::ZeroVector;
	FDelegateHandle TargetTransformUpdatedHandle;
	FRotator OrbitRotation = FRotator::ZeroRotator;
	FVector CurrentLookAheadOffset = FVector::ZeroVector;
	FVector LookAheadStopStartOffset = FVector::ZeroVector;
	float BaseYaw = 0.0f;
	float YawOffset = 0.0f;
	float DesiredArmLength = 0.0f;
	float LookAheadStopElapsed = 0.0f;
	uint64 LastPreparedFrame = MAX_uint64;
	bool bSnapPending = true;
	bool bReturningLookAheadToTarget = false;
	bool bHasStaticPivot = false;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitThirdPersonCameraProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|TPS", meta=(ClampMin="0.0", Units="cm"))
	float CameraDistance = 420.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|TPS", meta=(Units="cm"))
	FVector ShoulderOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|TPS", meta=(ClampMin="1.0", ClampMax="179.0", Units="deg"))
	float FieldOfView = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|TPS", meta=(ClampMin="0.0"))
	float CameraLagSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|TPS", meta=(ClampMin="0.0"))
	float RotationLagSpeed = 12.0f;
};

/** One Blueprint-composed TPS rig with blended Lowered, Armed, and Aiming framing. */
UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitThirdPersonCameraActor : public AGKitTargetCameraActor
{
	GENERATED_BODY()

public:
	AGKitThirdPersonCameraActor(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Third Person")
	void SetAiming(bool bAiming, float BlendSpeed = 10.0f);

	void SetThirdPersonStance(EGKitThirdPersonStance NewStance, float BlendSpeed = -1.0f);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Third Person")
	EGKitThirdPersonStance GetThirdPersonStance() const { return CurrentStance; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Third Person")
	void SetShoulderSide(EGKitCameraShoulderSide Side, float BlendSpeed = 10.0f);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Third Person")
	bool IsAiming() const { return CurrentStance == EGKitThirdPersonStance::Aiming; }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Third Person")
	void SnapToCurrentTarget();

	virtual void AddOrbitInput(FVector2D Input) override;
	virtual void AddZoomInput(float Input) override;
	virtual void PrepareCameraSource(float DeltaTime) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PostInitializeComponents() override;
	void ApplyLookRotationDelta(float YawDelta, float PitchDelta);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Look", meta=(ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float ThirdPersonMinimumPitch = -80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Look", meta=(ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float ThirdPersonMaximumPitch = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Stance")
	FGKitThirdPersonCameraProfile Lowered;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Stance")
	FGKitThirdPersonCameraProfile Armed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Stance")
	FGKitThirdPersonCameraProfile Aiming;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Third Person|Stance", meta=(ClampMin="0.0"))
	float StanceBlendSpeed = 8.0f;

private:
	const FGKitThirdPersonCameraProfile& GetProfileForStance(EGKitThirdPersonStance Stance) const;
	void ApplyCurrentStanceProfile();

	EGKitThirdPersonStance CurrentStance = EGKitThirdPersonStance::Lowered;
	FGKitThirdPersonCameraProfile TransitionStartProfile;
	FGKitThirdPersonCameraProfile TargetProfile;
	FGKitThirdPersonCameraProfile CurrentProfile;
	float StanceBlendAlpha = 1.0f;
	float ZoomOffset = 0.0f;
	float ShoulderSideBlend = 1.0f;
	float TargetShoulderSide = 1.0f;
	bool bStanceProfileInitialized = false;
};

