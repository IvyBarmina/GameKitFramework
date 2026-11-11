#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Animation/WidgetAnimationHandle.h"
#include "GKitTransitionOverlayWidget.generated.h"

class UBorder;
class UWidgetAnimation;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitTransitionFinished, bool, bToColor, bool, bSucceeded);

/** Authored fade presentation. An application-level owner controls its lifetime and viewport placement. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitTransitionOverlayWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Registers the authored full-screen Border used by native and animated fades. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Transitions", meta=(DisplayName="Register Fade Surface"))
	void RegisterFadeSurface(UBorder* Surface);

	/** Fades the registered surface to Color. A zero or negative duration applies the endpoint immediately. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Transitions", meta=(DisplayName="Fade To Color"))
	void FadeToColor(FLinearColor Color, float Duration);

	/** Fades the registered surface to transparent. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Transitions", meta=(DisplayName="Fade To Transparent"))
	void FadeToTransparent(float Duration);

	/** Starts the selected authored animation from the Play Fade Animation event. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Transitions", meta=(DisplayName="Animate Fade"))
	void AnimateFade(UWidgetAnimation* Animation, float Duration, FLinearColor Color, bool bReverse = false);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Transitions")
	bool IsFullyOpaque() const;

	/** Broadcasts for success, cancellation, missing authoring, and teardown. */
	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Transitions", meta=(DisplayName="Transition Finished"))
	FGKitTransitionFinished OnTransitionFinished;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Select an authored animation and call Animate Fade with the supplied parameters. */
	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Transitions", meta=(DisplayName="Play Fade Animation"))
	void PlayFadeAnimation(bool bToColor, FLinearColor Color, float Duration);

private:
	UPROPERTY(Transient)
	TObjectPtr<UBorder> FadeSurface;

	UPROPERTY(Transient)
	TObjectPtr<UWidgetAnimation> PlayingAnimation;

	FWidgetAnimationHandle AnimationHandle;
	FDelegateHandle AnimationFinishedHandle;
	FGuid FadeGeneration;
	FTSTicker::FDelegateHandle FadeTicker;
	float CurrentOpacity = 0.0f;
	float StartOpacity = 0.0f;
	float TargetOpacity = 0.0f;
	float ActiveDuration = 0.0f;
	float FadeElapsed = 0.0f;
	FLinearColor ActiveColor = FLinearColor::Black;
	bool bTearingDown = false;
	bool bUsingAuthoredFade = false;
	bool bActiveFadeToColor = false;

	void BeginFade(bool bToColor, FLinearColor Color, float Duration);
	bool TickFade(float DeltaTime);
	void CompleteFade(bool bSucceeded);
	void ApplyFallbackVisual();
	void StopOwnedAnimation();
};
