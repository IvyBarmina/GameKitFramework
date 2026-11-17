#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SpringArmComponent.h"
#include "GKitTargetCameraActor.generated.h"

class UCameraComponent;
class USceneComponent;

/** Spring arm that can be advanced by the owning camera manager before native POV evaluation. */
UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent, DisplayName="Camera Boom"))
class GAMEKITFRAMEWORK_API UGKitTargetCameraSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	UGKitTargetCameraSpringArmComponent(const FObjectInitializer& ObjectInitializer);
	void UpdateCameraArm(float DeltaTime, bool bSnap, float DesiredArmLength);

	/** How quickly the boom approaches a zoom distance selected from input. Zero applies zoom immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera Boom|Zoom", meta=(ClampMin="0.0"))
	float ZoomInterpolationSpeed = 8.0f;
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
	void SetTarget(AActor* NewTarget, bool bSnap = true);
	/** Rebinds to a target while keeping the current camera POV and recalculating runtime boom offset. */
	void SetTargetFromAuthoredCamera(AActor* NewTarget);
	/** Uses a fixed world-space pivot while preserving the rig's authored camera and boom offsets. */
	void SetOrbitPivotLocation(const FVector& WorldLocation);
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
	void AddOrbitInput(FVector2D Input);

	/** Applies one zoom input sample; positive input moves the camera closer. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	void AddZoomInput(float Input);

	/** Moves the boom immediately to the current target and clears its accumulated lag. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera")
	void SnapToTarget();

	/** Synchronizes the actor transform and advances the spring arm before camera POV evaluation. */
	void UpdateCameraSource(float DeltaTime);

	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	FRotator GetInitialCameraRotation() const { return InitialCameraRotation; }

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UnbindTarget();
	void HandleTargetTransformUpdated(USceneComponent* UpdatedComponent, EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport);
	UFUNCTION()
	void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UGKitTargetCameraSpringArmComponent> CameraBoom;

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

	TWeakObjectPtr<AActor> TargetActor;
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

