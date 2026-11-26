#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraShotComponent.generated.h"

class APlayerController;
class AGKitCameraDirector;
class UCameraComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCameraShotComponentActivated, FGuid, Handle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCameraShotComponentEnded, FGuid, Handle, EGKitCameraShotEndReason, Reason);

/** Details-authored wrapper around one CameraDirector shot request. It owns only its request handle. */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent, DisplayName="GKit Camera Shot"))
class GAMEKITFRAMEWORK_API UGKitCameraShotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Use the owning Actor as the source. Turn this off to select an external Camera Source or a Rig Class. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Source", meta=(DisplayName="Use Owner as Source", ToolTip="Use the owning Actor as the Camera Source. The source must expose an unambiguous Camera Operator, unless an explicit Camera Component is selected."))
	bool bUseOwnerAsSource = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Source", meta=(EditCondition="!bUseOwnerAsSource", EditConditionHides, ToolTip="Optional external source Actor. Leave empty when selecting Rig Class. The source must expose an unambiguous Camera Operator unless Camera Component is assigned."))
	TObjectPtr<AActor> CameraSource = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Source", meta=(ToolTip="Optional Camera Component owned by the selected source. Leave empty to use the source's Camera Operator camera."))
	TObjectPtr<UCameraComponent> CameraComponent = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Source", meta=(EditCondition="!bUseOwnerAsSource", EditConditionHides, ToolTip="Spawn this rig class for the shot instead of using a Camera Source. Turn off Use Owner as Source and leave Camera Source empty."))
	TSubclassOf<AActor> RigClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Activation", meta=(ToolTip="Optional Keep/Set/Clear changes for the selected rig's Anchor and separate Aim Target."))
	FGKitCameraActivation Activation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Transition", meta=(ToolTip="Transition from the current request to this shot. The hold timer begins only after this transition finishes and the shot is the visible top request."))
	FGKitCameraTransition EntryTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Transition", meta=(ToolTip="Transition back to the underlying request when the shot completes, stops or is interrupted. Zero duration cuts; an unspecified transition uses the Director default."))
	FGKitCameraTransition ExitTransition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Timing", meta=(EditCondition="!bHoldUntilReleased", EditConditionHides, ClampMin="0.01", Units="s", ToolTip="Visible active time after entry completes. Time does not elapse while another request or Sequencer owns the view."))
	float HoldDuration = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Timing", meta=(ToolTip="Keep this shot until Stop is called. Hold Duration is ignored."))
	bool bHoldUntilReleased = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera Shot|Return", meta=(ToolTip="Resume restores the previous rig's logical view state while following current targets. Reinitialize calculates fresh transient state from the current Pawn, Controller and targets."))
	EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(AdvancedDisplay="PlayerController", ToolTip="Start this authored shot through the owning local GKit Camera Director. Returns this component's request handle."))
	FGuid Play(APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(ToolTip="Release this component's current shot handle. Does not affect other Camera requests."))
	bool Stop();

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Shot")
	bool IsPlaying() const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Shot")
	FGuid GetHandle() const { return ActiveHandle; }

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot")
	FGKitCameraShotComponentActivated OnActivated;

	UPROPERTY(BlueprintAssignable, Category="GKit|Camera|Shot")
	FGKitCameraShotComponentEnded OnEnded;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AGKitCameraDirector> ActiveDirector;
	FGuid ActiveHandle;

	void RemoveDirectorBindings(AGKitCameraDirector* Director);
	UFUNCTION() void HandleDirectorShotActivated(FGuid Handle);
	UFUNCTION() void HandleDirectorShotEnded(FGuid Handle, EGKitCameraShotEndReason Reason);
};
