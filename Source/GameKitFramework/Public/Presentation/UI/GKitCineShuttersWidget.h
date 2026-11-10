#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Animation/WidgetAnimationHandle.h"
#include "GKitCineShuttersWidget.generated.h"

class UWidgetAnimation;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitCineShuttersTransitionFinished, bool, bShowing, bool, bSucceeded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGKitCineShuttersRequestFinished, FGuid, RequestId, bool, bShowing, bool, bSucceeded);

/** Authored shutter widget. C++ owns requests and cancellation; the Widget Blueprint owns animation selection. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitCineShuttersWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Screen Effects|Cine Shutters")
	void ShowShutters(float Duration);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Screen Effects|Cine Shutters")
	void HideShutters(float Duration);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Screen Effects|Authoring")
	void AnimateShutters(UWidgetAnimation* Animation, float Duration, bool bReverse = false);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Screen Effects")
	void CancelActiveShutters();

	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Screen Effects")
	FGKitCineShuttersTransitionFinished OnTransitionFinished;

	UPROPERTY(Transient)
	FGKitCineShuttersRequestFinished OnRequestFinished;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Screen Effects")
	void PlayShowAnimation(float Duration);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Screen Effects")
	void PlayHideAnimation(float Duration);

private:
	FGuid ActiveRequestId;
	UPROPERTY(Transient)
	TObjectPtr<UWidgetAnimation> PlayingAnimation;
	FWidgetAnimationHandle AnimationHandle;
	FDelegateHandle AnimationFinishedHandle;
	float ActiveDuration = 0.0f;
	bool bAnimationSelected = false;
	bool bCurrentlyShowing = false;
	bool bTearingDown = false;
	bool bActiveRequestShowsShutters = false;

	void RequestShutters(FGuid RequestId, bool bShow, float Duration);
	void CancelShutters(FGuid RequestId);
	void FinishRequest(FGuid RequestId, bool bSucceeded);
	void StopOwnedAnimation();
};
