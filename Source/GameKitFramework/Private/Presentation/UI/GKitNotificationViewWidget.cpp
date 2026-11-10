#include "Presentation/UI/GKitNotificationViewWidget.h"

#include "Engine/World.h"
#include "TimerManager.h"

void UGKitNotificationViewWidget::PresentNotification(const FGKitNotificationRequest& Request)
{
	ClearDisplayTimer();
	CurrentNotification = Request;
	PresentationPhase = EPresentationPhase::Showing;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	OnNotificationDataChanged(CurrentNotification);
	PlayShowAnimation();
}

void UGKitNotificationViewWidget::NotifyShowAnimationFinished()
{
	if (PresentationPhase != EPresentationPhase::Showing) return;
	PresentationPhase = EPresentationPhase::Holding;
	const float DisplayTime = FMath::Max(0.0f, CurrentNotification.DisplayTimeSeconds);
	if (DisplayTime <= KINDA_SMALL_NUMBER) { BeginHide(); return; }
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(DisplayTimerHandle, this, &UGKitNotificationViewWidget::BeginHide, DisplayTime, false);
		return;
	}
	BeginHide();
}

void UGKitNotificationViewWidget::NotifyHideAnimationFinished()
{
	if (PresentationPhase != EPresentationPhase::Hiding) return;
	ClearDisplayTimer();
	PresentationPhase = EPresentationPhase::Idle;
	SetVisibility(ESlateVisibility::Collapsed);
	OnPresentationFinished.Broadcast(this);
}

void UGKitNotificationViewWidget::PlayShowAnimation_Implementation() { NotifyShowAnimationFinished(); }
void UGKitNotificationViewWidget::PlayHideAnimation_Implementation() { NotifyHideAnimationFinished(); }

void UGKitNotificationViewWidget::NativeDestruct()
{
	ClearDisplayTimer();
	OnPresentationFinished.Clear();
	PresentationPhase = EPresentationPhase::Idle;
	Super::NativeDestruct();
}

void UGKitNotificationViewWidget::BeginHide()
{
	if (PresentationPhase != EPresentationPhase::Holding) return;
	ClearDisplayTimer();
	PresentationPhase = EPresentationPhase::Hiding;
	PlayHideAnimation();
}

void UGKitNotificationViewWidget::ClearDisplayTimer()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(DisplayTimerHandle);
	DisplayTimerHandle.Invalidate();
}
