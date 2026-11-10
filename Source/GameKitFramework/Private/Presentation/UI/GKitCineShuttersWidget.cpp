#include "Presentation/UI/GKitCineShuttersWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Animation/WidgetAnimationState.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCineShutters, Log, All);

void UGKitCineShuttersWidget::NativeConstruct()
{
	bTearingDown = false;
	SetVisibility(bCurrentlyShowing ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Super::NativeConstruct();
}

void UGKitCineShuttersWidget::ShowShutters(const float Duration) { RequestShutters(FGuid::NewGuid(), true, Duration); }
void UGKitCineShuttersWidget::HideShutters(const float Duration) { RequestShutters(FGuid::NewGuid(), false, Duration); }

void UGKitCineShuttersWidget::RequestShutters(const FGuid RequestId, const bool bShow, const float Duration)
{
	if (!RequestId.IsValid()) return;
	if (bTearingDown) { OnRequestFinished.Broadcast(RequestId, bShow, false); return; }
	const FGuid PreviousRequestId = ActiveRequestId;
	const bool bPreviousRequestWasShowing = bActiveRequestShowsShutters;
	ActiveRequestId = RequestId;
	bActiveRequestShowsShutters = bShow;
	ActiveDuration = FMath::IsFinite(Duration) ? FMath::Max(0.0f, Duration) : 0.0f;
	bAnimationSelected = false;
	StopOwnedAnimation();
	if (PreviousRequestId.IsValid())
	{
		OnRequestFinished.Broadcast(PreviousRequestId, bPreviousRequestWasShowing, false);
		OnTransitionFinished.Broadcast(bPreviousRequestWasShowing, false);
	}
	if (ActiveRequestId != RequestId) return;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (bShow) PlayShowAnimation(ActiveDuration); else PlayHideAnimation(ActiveDuration);
	if (ActiveRequestId == RequestId && !bAnimationSelected) FinishRequest(RequestId, true);
}

void UGKitCineShuttersWidget::AnimateShutters(UWidgetAnimation* Animation, const float Duration, const bool bReverse)
{
	const FGuid Request = ActiveRequestId;
	if (!Request.IsValid() || bTearingDown) return;
	bAnimationSelected = true;
	ActiveDuration = FMath::IsFinite(Duration) ? FMath::Max(0.0f, Duration) : 0.0f;
	StopOwnedAnimation();
	if (ActiveRequestId != Request) return;
	if (!IsValid(Animation))
	{
		UE_LOG(LogGKitCineShutters, Error, TEXT("%s: Animate Shutters requires an animation."), *GetName());
		FinishRequest(Request, false);
		return;
	}
	PlayingAnimation = Animation;
	const float Length = FMath::Max(0.0f, Animation->GetEndTime() - Animation->GetStartTime());
	const EUMGSequencePlayMode::Type Mode = bReverse ? EUMGSequencePlayMode::Reverse : EUMGSequencePlayMode::Forward;
	if (ActiveDuration <= KINDA_SMALL_NUMBER || Length <= KINDA_SMALL_NUMBER)
	{
		const FWidgetAnimationHandle Started = PlayAnimation(Animation, Length, 1, Mode, 1.0f, false);
		if (ActiveRequestId != Request) return;
		AnimationHandle = Started;
		FlushAnimations();
		if (ActiveRequestId != Request) return;
		StopOwnedAnimation();
		if (ActiveRequestId != Request) return;
		FinishRequest(Request, true);
		return;
	}
	const FWidgetAnimationHandle Started = PlayAnimation(Animation, 0.0f, 1, Mode, Length / ActiveDuration, false);
	if (ActiveRequestId != Request) return;
	AnimationHandle = Started;
	if (TSharedPtr<FWidgetAnimationState> State = AnimationHandle.PinAnimationState())
	{
		AnimationFinishedHandle = State->GetOnWidgetAnimationFinished().AddWeakLambda(this, [this, Request](FWidgetAnimationState&) { FinishRequest(Request, true); });
	}
	else FinishRequest(Request, false);
}

void UGKitCineShuttersWidget::StopOwnedAnimation()
{
	if (TSharedPtr<FWidgetAnimationState> State = AnimationHandle.PinAnimationState()) State->GetOnWidgetAnimationFinished().Remove(AnimationFinishedHandle);
	AnimationFinishedHandle.Reset();
	AnimationHandle = FWidgetAnimationHandle();
	UWidgetAnimation* Animation = PlayingAnimation;
	PlayingAnimation = nullptr;
	if (Animation && IsAnimationPlaying(Animation)) { StopAnimation(Animation); FlushAnimations(); }
}

void UGKitCineShuttersWidget::CancelShutters(const FGuid RequestId)
{
	if (!RequestId.IsValid() || RequestId != ActiveRequestId) return;
	FinishRequest(RequestId, false);
}

void UGKitCineShuttersWidget::CancelActiveShutters() { CancelShutters(ActiveRequestId); }

void UGKitCineShuttersWidget::NativeDestruct()
{
	const FGuid RequestToCancel = ActiveRequestId;
	bTearingDown = true;
	FinishRequest(RequestToCancel, false);
	Super::NativeDestruct();
}

void UGKitCineShuttersWidget::FinishRequest(const FGuid RequestId, const bool bSucceeded)
{
	if (!RequestId.IsValid() || ActiveRequestId != RequestId) return;
	const bool bWasShowing = bActiveRequestShowsShutters;
	ActiveRequestId.Invalidate();
	if (bSucceeded) { bCurrentlyShowing = bWasShowing; SetVisibility(bWasShowing ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed); }
	StopOwnedAnimation();
	OnRequestFinished.Broadcast(RequestId, bWasShowing, bSucceeded);
	OnTransitionFinished.Broadcast(bWasShowing, bSucceeded);
}
