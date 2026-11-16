#include "Presentation/UI/GKitInteractionViewWidget.h"

void UGKitInteractionViewWidget::SetInteractionViewData(const FGKitInteractionPresentationData& ViewData)
{
	CurrentInteractionView = ViewData;
	SetVisibility(ViewData.IsVisible() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	OnInteractionViewDataChanged(CurrentInteractionView);
}
