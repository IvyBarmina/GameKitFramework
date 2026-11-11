#include "Application/Presentation/GKitTransitionOverlayWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Animation/WidgetAnimationState.h"
#include "Components/Border.h"

void UGKitTransitionOverlayWidget::RegisterFadeSurface(UBorder* Surface)
{
	if (FadeSurface == Surface) return;
	FadeSurface = Surface;
	if (FadeSurface)
	{
		FadeSurface->SetBrushColor(ActiveColor);
		FadeSurface->SetRenderOpacity(CurrentOpacity);
	}
	CompleteFade(false);
}

bool UGKitTransitionOverlayWidget::IsFullyOpaque() const
{
	return IsValid(FadeSurface) && CurrentOpacity >= 0.999f
		&& IsVisible() && GetRenderOpacity() >= 0.999f
		&& FadeSurface->IsVisible() && FadeSurface->GetRenderOpacity() >= 0.999f
		&& FadeSurface->GetBrushColor().A >= 0.999f;
}

void UGKitTransitionOverlayWidget::NativeConstruct()
{
	SetColorAndOpacity(FLinearColor::White);
	bTearingDown = false;
	SetRenderOpacity(1.0f);
	SetVisibility(CurrentOpacity > KINDA_SMALL_NUMBER ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Super::NativeConstruct();
}

void UGKitTransitionOverlayWidget::NativeDestruct()
{
	bTearingDown = true;
	CompleteFade(false);
	Super::NativeDestruct();
}

void UGKitTransitionOverlayWidget::FadeToColor(const FLinearColor Color, const float Duration)
{
	BeginFade(true, Color, Duration);
}

void UGKitTransitionOverlayWidget::FadeToTransparent(const float Duration)
{
	BeginFade(false, ActiveColor, Duration);
}

void UGKitTransitionOverlayWidget::BeginFade(const bool bToColor, const FLinearColor Color, const float Duration)
{
	if (bTearingDown)
	{
		OnTransitionFinished.Broadcast(bToColor, false);
		return;
	}

	const bool bHadActiveFade = FadeGeneration.IsValid();
	const bool bPreviousFadeToColor = bActiveFadeToColor;
	const FGuid Generation = FGuid::NewGuid();
	FadeGeneration = Generation;

	if (FadeTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(FadeTicker);
	FadeTicker.Reset();
	bActiveFadeToColor = bToColor;
	ActiveColor = Color;
	StartOpacity = IsValid(FadeSurface) ? FadeSurface->GetRenderOpacity() : CurrentOpacity;
	CurrentOpacity = StartOpacity;
	TargetOpacity = bToColor ? 1.0f : 0.0f;
	ActiveDuration = FMath::IsFinite(Duration) ? FMath::Max(0.0f, Duration) : 0.0f;
	FadeElapsed = 0.0f;
	bUsingAuthoredFade = false;
	StopOwnedAnimation();

	if (bHadActiveFade)
	{
		OnTransitionFinished.Broadcast(bPreviousFadeToColor, false);
	}
	if (FadeGeneration != Generation) return;

	if (!IsValid(FadeSurface))
	{
		CompleteFade(false);
		return;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	SetColorAndOpacity(FLinearColor::White);
	SetRenderOpacity(1.0f);
	FadeSurface->SetBrushColor(Color);
	PlayFadeAnimation(bToColor, Color, ActiveDuration);
	if (FadeGeneration != Generation || bUsingAuthoredFade) return;

	if (ActiveDuration <= KINDA_SMALL_NUMBER)
	{
		CurrentOpacity = TargetOpacity;
		ApplyFallbackVisual();
		CompleteFade(true);
		return;
	}

	FadeTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UGKitTransitionOverlayWidget::TickFade));
}

void UGKitTransitionOverlayWidget::AnimateFade(
	UWidgetAnimation* Animation, const float Duration, const FLinearColor Color, const bool bReverse)
{
	if (!FadeGeneration.IsValid() || bTearingDown) return;
	const FGuid Generation = FadeGeneration;
	const auto IsCurrent = [this, Generation]()
	{
		return FadeGeneration == Generation && !bTearingDown;
	};

	bUsingAuthoredFade = true;
	ActiveDuration = FMath::IsFinite(Duration) ? FMath::Max(0.0f, Duration) : 0.0f;
	ActiveColor = Color;
	if (IsValid(FadeSurface)) FadeSurface->SetBrushColor(ActiveColor);
	if (FadeTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(FadeTicker);
	FadeTicker.Reset();
	StopOwnedAnimation();
	if (!IsCurrent()) return;

	if (!IsValid(Animation))
	{
		CompleteFade(false);
		return;
	}

	PlayingAnimation = Animation;
	const float Length = FMath::Max(0.0f, Animation->GetEndTime() - Animation->GetStartTime());
	const EUMGSequencePlayMode::Type Mode = bReverse ? EUMGSequencePlayMode::Reverse : EUMGSequencePlayMode::Forward;
	if (ActiveDuration <= KINDA_SMALL_NUMBER || Length <= KINDA_SMALL_NUMBER)
	{
		const FWidgetAnimationHandle Started = PlayAnimation(Animation, Length, 1, Mode, 1.0f, false);
		if (!IsCurrent()) return;
		AnimationHandle = Started;
		FlushAnimations();
		if (!IsCurrent()) return;
		StopOwnedAnimation();
		if (!IsCurrent()) return;
		CompleteFade(true);
		return;
	}

	const FWidgetAnimationHandle Started = PlayAnimation(Animation, 0.0f, 1, Mode, Length / ActiveDuration, false);
	if (!IsCurrent()) return;
	AnimationHandle = Started;
	if (TSharedPtr<FWidgetAnimationState> State = AnimationHandle.PinAnimationState())
	{
		AnimationFinishedHandle = State->GetOnWidgetAnimationFinished().AddWeakLambda(
			this, [this, Generation](FWidgetAnimationState&)
			{
				if (FadeGeneration == Generation) CompleteFade(true);
			});
	}
	else
	{
		CompleteFade(false);
	}
}

void UGKitTransitionOverlayWidget::StopOwnedAnimation()
{
	if (TSharedPtr<FWidgetAnimationState> State = AnimationHandle.PinAnimationState())
	{
		State->GetOnWidgetAnimationFinished().Remove(AnimationFinishedHandle);
	}
	AnimationFinishedHandle.Reset();
	AnimationHandle = FWidgetAnimationHandle();
	UWidgetAnimation* Animation = PlayingAnimation;
	PlayingAnimation = nullptr;
	if (Animation && IsAnimationPlaying(Animation))
	{
		StopAnimation(Animation);
		FlushAnimations();
	}
}

bool UGKitTransitionOverlayWidget::TickFade(const float DeltaTime)
{
	if (!FadeGeneration.IsValid())
	{
		FadeTicker.Reset();
		return false;
	}

	FadeElapsed += FMath::Max(0.0f, DeltaTime);
	const float Alpha = ActiveDuration <= KINDA_SMALL_NUMBER
		? 1.0f
		: FMath::Clamp(FadeElapsed / ActiveDuration, 0.0f, 1.0f);
	CurrentOpacity = FMath::Lerp(StartOpacity, TargetOpacity, Alpha);
	if (!IsValid(FadeSurface))
	{
		FadeTicker.Reset();
		CompleteFade(false);
		return false;
	}

	ApplyFallbackVisual();
	if (Alpha >= 1.0f)
	{
		FadeTicker.Reset();
		CompleteFade(true);
		return false;
	}
	return true;
}

void UGKitTransitionOverlayWidget::CompleteFade(const bool bSucceeded)
{
	if (!FadeGeneration.IsValid()) return;
	const bool bCompletedToColor = bActiveFadeToColor;
	FadeGeneration.Invalidate();
	bUsingAuthoredFade = false;
	if (FadeTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(FadeTicker);
	FadeTicker.Reset();

	if (bSucceeded)
	{
		CurrentOpacity = TargetOpacity;
		ApplyFallbackVisual();
		if (CurrentOpacity <= KINDA_SMALL_NUMBER) SetVisibility(ESlateVisibility::Collapsed);
	}
	StopOwnedAnimation();
	OnTransitionFinished.Broadcast(bCompletedToColor, bSucceeded);
}

void UGKitTransitionOverlayWidget::ApplyFallbackVisual()
{
	if (FadeSurface)
	{
		FadeSurface->SetBrushColor(ActiveColor);
		FadeSurface->SetRenderOpacity(CurrentOpacity);
	}
}
