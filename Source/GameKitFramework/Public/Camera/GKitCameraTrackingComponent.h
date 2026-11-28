#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "Curves/CurveFloat.h"
#include "GKitCameraTrackingComponent.generated.h"

class USceneComponent;

/** Damped Track that reads an Actor, Component, Socket, or fixed world transform and resolves its own world transform. It never attaches to or moves the source. An owning Operator evaluates it before the Spring Arm. */
UCLASS(ClassGroup=Camera, BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent, DisplayName="Camera Tracking", ToolTip="Damped Track that resolves a separate world-space target point. It reads the selected source but never attaches to or moves it."))
class GAMEKITFRAMEWORK_API UGKitCameraTrackingComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UGKitCameraTrackingComponent(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTargetActor(AActor* NewTarget, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTargetComponent(USceneComponent* NewTarget, FName Socket = NAME_None, bool bSnap = true);
	void SetWorldTransform(FTransform NewWorldTransform, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetWorldPoint(FVector WorldPoint, bool bSnap = true);
	void ClearTarget(bool bSnap = true);
	FGKitCameraTarget CaptureTarget(EGKitCameraTargetAction& OutAction) const;
	void ApplyTarget(const FGKitCameraTarget& Target, EGKitCameraTargetAction Action, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTrackingSettings(const FGKitCameraTrackingSettings& NewSettings, bool bSnap = false);
	void SetNormalizedZoomAlpha(float Value);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SnapToTarget();

	/** Re-captures the authored world-rotation reference after the owning rig receives its initial orientation. */
	void RebaseAuthoredWorldRotation();

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Tracking")
	FTransform GetResolvedWorldTransform() const { return ResolvedWorldTransform; }
	/** Raw world target to begin an absolute move from the current resolved point, compensating authored offsets once. */
	FTransform GetMoveStartWorldTransform() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Tracking")
	bool HasValidTrackingSource() const;

	/** Called once by the owning operator before its spring arm evaluation. */
	FTransform EvaluateTracking(float DeltaTime, bool bForceSnap = false);
	/** Draws source, desired and resolved transform samples for one frame. Called by the owning Operator's debug option. */
	void DrawDebugTracking() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Tracked Transform Source", ToolTip="Select whether this Damped Track reads its desired world transform from an Actor, Scene Component, socket, fixed world transform, or no source. Evaluation moves this tracking component only."))
	EGKitCameraTrackingSource TrackingSource = EGKitCameraTrackingSource::Actor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Target Actor", EditCondition="TrackingSource == EGKitCameraTrackingSource::Actor", EditConditionHides, ToolTip="Actor whose world transform is read when Tracked Transform Source is Actor. Evaluation never attaches to or moves this Actor."))
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Target Component", EditCondition="TrackingSource == EGKitCameraTrackingSource::Component || TrackingSource == EGKitCameraTrackingSource::Socket", EditConditionHides, ToolTip="Scene Component whose world transform is read. Select Socket source to read one of its sockets. This component is not modified."))
	TObjectPtr<USceneComponent> TargetComponent = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Target Socket", EditCondition="TrackingSource == EGKitCameraTrackingSource::Socket", EditConditionHides, ToolTip="Socket on Target Component whose world transform is read. A missing socket falls back to the component transform."))
	FName TargetSocket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="World Transform", EditCondition="TrackingSource == EGKitCameraTrackingSource::WorldTransform", EditConditionHides, ToolTip="Fixed world-space transform read on each EvaluateTracking call. It does not follow any Actor or Component."))
	FTransform WorldTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Tracking Settings", ShowOnlyInnerProperties, ToolTip="Offset, source rotation binding, damping, and velocity look-ahead applied by this Damped Track when its Operator evaluates the camera."))
	FGKitCameraTrackingSettings TrackingSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Teleport Snap Distance", ClampMin="0.0", Units="cm", ToolTip="If the source's desired position moves farther than this distance in one tracking evaluation, snap this tracking component to avoid a long damping trail. Zero disables this test."))
	float TeleportSnapDistance = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(DisplayName="Look Ahead By Zoom Curve", ToolTip="Optional curve mapping normalized SpringArm zoom distance (0 at minimum length, 1 at maximum) to this tracking point's velocity look-ahead scale."))
	FRuntimeFloatCurve LookAheadByZoomCurve;

private:
	virtual void BeginPlay() override;
	bool ResolveSource(FTransform& OutTransform, FVector& OutVelocity) const;
	void InvalidateFilter(bool bSnap);

	FTransform ResolvedWorldTransform = FTransform::Identity;
	FTransform DesiredWorldTransform = FTransform::Identity;
	FQuat AuthoredWorldRotation = FQuat::Identity;
	FQuat CapturedSourceRotation = FQuat::Identity;
	FVector CurrentLookAheadOffset = FVector::ZeroVector;
	FVector StopReturnStartOffset = FVector::ZeroVector;
	float StopReturnElapsed = 0.0f;
	float NormalizedZoomAlpha = 1.0f;
	uint64 LastEvaluatedFrame = MAX_uint64;
	bool bInitialized = false;
	bool bSnapPending = true;
	bool bReturningLookAhead = false;
	bool bWarnedInvalidSource = false;
};
