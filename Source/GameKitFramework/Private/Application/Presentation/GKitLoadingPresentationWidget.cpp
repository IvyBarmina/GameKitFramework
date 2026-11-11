#include "Application/Presentation/GKitLoadingPresentationWidget.h"

#include "Engine/World.h"
#include "TimerManager.h"

void UGKitLoadingPresentationWidget::BeginLoadingPresentation()
{
	if (bStarted) return;
	bStarted = true;
	AdvanceTip();
	if (!Tips.IsEmpty() && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(TipTimer, this, &UGKitLoadingPresentationWidget::AdvanceTip,
			FMath::Max(1.0f, TipIntervalSeconds), true);
	}
}

void UGKitLoadingPresentationWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bStarted) return;
	bStarted = false;
	OnLoadingPresentationReady.Broadcast();
}

void UGKitLoadingPresentationWidget::SetDestinationReady(const bool bReady)
{
	if (bDestinationReady == bReady) return;
	bDestinationReady = bReady;
	LoadingReadinessChanged(bDestinationReady);
}

void UGKitLoadingPresentationWidget::SetDestinationPackageProgress(const float Progress)
{
	const float NormalizedProgress = Progress >= 0.0f ? FMath::Clamp(Progress, 0.0f, 100.0f) : -1.0f;
	if (FMath::IsNearlyEqual(DestinationPackageProgress, NormalizedProgress)) return;
	DestinationPackageProgress = NormalizedProgress;
	DestinationPackageProgressChanged(DestinationPackageProgress);
}

void UGKitLoadingPresentationWidget::SetLoadingStatus(const FText& Status)
{
	if (LoadingStatus.EqualTo(Status)) return;
	LoadingStatus = Status;
	LoadingStatusChanged(LoadingStatus);
}

bool UGKitLoadingPresentationWidget::RequestManualContinue()
{
	if (!bDestinationReady || bDeparturePending) return false;
	OnManualContinueRequested.Broadcast();
	return true;
}

void UGKitLoadingPresentationWidget::RequestDeparture()
{
	if (bDeparturePending) return;
	bDeparturePending = true;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(TipTimer);
	if (GetClass()->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(UGKitLoadingPresentationWidget, DepartureAnimationRequested)))
	{
		DepartureAnimationRequested();
	}
	else
	{
		CompleteDepartureAnimation();
	}
}

void UGKitLoadingPresentationWidget::CompleteDepartureAnimation()
{
	if (!bDeparturePending) return;
	bDeparturePending = false;
	OnDepartureFinished.Broadcast();
}

void UGKitLoadingPresentationWidget::NativeDestruct()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(TipTimer);
	Super::NativeDestruct();
}

void UGKitLoadingPresentationWidget::AdvanceTip()
{
	if (Tips.IsEmpty()) return;
	CurrentTipIndex = (CurrentTipIndex + 1) % Tips.Num();
	LoadingTipChanged(Tips[CurrentTipIndex], CurrentTipIndex);
}
