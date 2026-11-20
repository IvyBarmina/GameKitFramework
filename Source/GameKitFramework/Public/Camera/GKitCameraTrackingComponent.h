#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "Curves/CurveFloat.h"
#include "GKitCameraTrackingComponent.generated.h"

class USceneComponent;

/** Resolves an external camera point without attaching this rig component to the target. */
UCLASS(ClassGroup=Camera, BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent, DisplayName="Camera Tracking"))
class GAMEKITFRAMEWORK_API UGKitCameraTrackingComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UGKitCameraTrackingComponent(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTargetActor(AActor* NewTarget, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTargetComponent(USceneComponent* NewTarget, FName Socket = NAME_None, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetWorldPoint(FVector WorldPoint, bool bSnap = true);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SetTrackingSettings(const FGKitCameraTrackingSettings& NewSettings, bool bSnap = false);
	void SetNormalizedZoomAlpha(float Value) { NormalizedZoomAlpha = FMath::Clamp(Value, 0.0f, 1.0f); }

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Tracking")
	void SnapToTarget();

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Tracking")
	FTransform GetResolvedWorldTransform() const { return ResolvedWorldTransform; }

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Tracking")
	bool HasValidTrackingSource() const;

	/** Called once by the owning operator before its spring arm evaluation. */
	FTransform EvaluateTracking(float DeltaTime, bool bForceSnap = false);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking")
	EGKitCameraTrackingSource TrackingSource = EGKitCameraTrackingSource::Actor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(EditCondition="TrackingSource == EGKitCameraTrackingSource::Actor", EditConditionHides))
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(EditCondition="TrackingSource == EGKitCameraTrackingSource::Component || TrackingSource == EGKitCameraTrackingSource::Socket", EditConditionHides))
	TObjectPtr<USceneComponent> TargetComponent = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(EditCondition="TrackingSource == EGKitCameraTrackingSource::Socket", EditConditionHides))
	FName TargetSocket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(EditCondition="TrackingSource == EGKitCameraTrackingSource::WorldPoint", EditConditionHides, Units="cm"))
	FVector WorldPoint = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ShowOnlyInnerProperties))
	FGKitCameraTrackingSettings TrackingSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking", meta=(ClampMin="0.0", Units="cm"))
	float TeleportSnapDistance = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Tracking")
	FRuntimeFloatCurve LookAheadByZoomCurve;

private:
	virtual void BeginPlay() override;
	bool ResolveSource(FTransform& OutTransform, FVector& OutVelocity) const;
	void InvalidateFilter(bool bSnap);

	FTransform ResolvedWorldTransform = FTransform::Identity;
	FQuat AuthoredWorldRotation = FQuat::Identity;
	FVector CurrentLookAheadOffset = FVector::ZeroVector;
	FVector StopReturnStartOffset = FVector::ZeroVector;
	float StopReturnElapsed = 0.0f;
	float NormalizedZoomAlpha = 1.0f;
	uint64 LastEvaluatedFrame = MAX_uint64;
	bool bInitialized = false;
	bool bHasAuthoredWorldRotation = false;
	bool bSnapPending = true;
	bool bReturningLookAhead = false;
};
