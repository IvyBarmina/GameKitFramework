#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "GKitMoveCameraAsyncAction.generated.h"

class APlayerController;
class AGKitCameraDirector;
class UGKitCameraTrackingComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitMoveCameraHandleEvent, FGuid, CameraHandle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitMoveCameraFailed);

/** One transient transform interpolation on a Director-created camera resource. */
UCLASS(BlueprintType, meta=(ExposedAsyncProxy="AsyncAction"))
class GAMEKITFRAMEWORK_API UGKitMoveCameraAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Movement", meta=(ToolTip="The async interpolation finished writing the requested world transform to the Simple Camera or DampedTrack target. For a GKit rig this does not mean DampedTrack, SpringArm, or CameraComponent has finished settling at the final POV."))
	FGKitMoveCameraHandleEvent Completed;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Movement", meta=(ToolTip="This movement was explicitly cancelled, replaced by another movement, released, or its source ended."))
	FGKitMoveCameraHandleEvent Cancelled;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Movement", meta=(ToolTip="The camera handle, movement target, world, or required rig Anchor was invalid."))
	FGKitMoveCameraFailed Failed;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Movement", meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject", AdvancedDisplay="BlendExponent,PlayerController", DisplayName="Move Camera To Transform", ToolTip="Move a Director-created Simple CameraActor to an absolute world transform. This is independent of ViewTarget blending."))
	static UGKitMoveCameraAsyncAction* MoveCameraToTransform(UObject* WorldContextObject, FGuid CameraHandle,
		FTransform WorldTransform, float Duration = 1.0f, EViewTargetBlendFunction Easing = VTBlend_Cubic,
		float BlendExponent = 2.0f, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Movement", meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject", AdvancedDisplay="BlendExponent,PlayerController", DisplayName="Move Rig Anchor To Transform", ToolTip="Interpolate the DampedTrack Anchor target of a Director-created GKit rig from its current resolved visual point to this absolute world target. Authored Position Offset is compensated at the start and applied once during evaluation. This changes only the Anchor target, not Aim Target or Composer, and does not write the rig Actor or final CameraComponent transform. Completed means target interpolation ended; damping may still be settling."))
	static UGKitMoveCameraAsyncAction* MoveRigAnchorToTransform(UObject* WorldContextObject, FGuid CameraHandle,
		FTransform WorldAnchorTransform, float Duration = 1.0f, EViewTargetBlendFunction Easing = VTBlend_Cubic,
		float BlendExponent = 2.0f, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Movement", meta=(ToolTip="Cancel this movement. The camera remains at its current transform or Anchor target."))
	bool Cancel();

	virtual void Activate() override;

private:
	TWeakObjectPtr<UObject> WorldContext;
	TWeakObjectPtr<AActor> ContextActor;
	TWeakObjectPtr<APlayerController> RequestedController;
	TWeakObjectPtr<APlayerController> ActiveController;
	TWeakObjectPtr<AGKitCameraDirector> Director;
	TWeakObjectPtr<AActor> Source;
	TWeakObjectPtr<UGKitCameraTrackingComponent> Anchor;
	FGuid CameraHandle;
	FTransform StartTransform = FTransform::Identity;
	FTransform TargetTransform = FTransform::Identity;
	EViewTargetBlendFunction Easing = VTBlend_Cubic;
	float Duration = 1.0f;
	float BlendExponent = 2.0f;
	double StartTimeSeconds = 0.0;
	bool bMoveRigAnchor = false;
	bool bTerminal = false;
	bool bContextActorRequired = false;

	UFUNCTION() void HandleSourceEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void TickMovement();
	bool ApplyMovement(float Alpha);
	void FinishCompleted();
	void FinishCancelled();
	void Fail();
	void Finish();
};
