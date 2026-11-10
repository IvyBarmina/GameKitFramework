#include "Presentation/UI/GKitWindowWidget.h"

void UGKitWindowWidget::InitializeWindow(const FInstancedStruct& InWindowData)
{
	// A pooled CommonUI instance must never carry an unfinished transition into a fresh open.
	DiscardUncommittedContextData();
	CurrentWindowData = InWindowData;
	NativeOnWindowDataInitialized(CurrentWindowData);
}

bool UGKitWindowWidget::RequestWindowContextUpdate(const FInstancedStruct& NewWindowData)
{
	if (bContextUpdateInProgress)
	{
		// Deterministic latest-wins rule: retain only one pending request behind the in-flight transition.
		if (bHasPendingWindowData)
		{
			NativeOnUncommittedWindowDataDiscarded(PendingWindowData);
		}

		PendingWindowData = NewWindowData;
		bHasPendingWindowData = true;
		return true;
	}

	TransitionTargetWindowData = NewWindowData;
	bContextUpdateInProgress = true;

	const bool bWaitForExplicitCompletion = NativeOnWindowContextUpdateRequested(
		CurrentWindowData,
		TransitionTargetWindowData);

	// Blueprint may complete synchronously from inside its request hook. Do not commit twice.
	if (!bWaitForExplicitCompletion && bContextUpdateInProgress)
	{
		CompleteWindowContextUpdate();
	}

	return true;
}

bool UGKitWindowWidget::CompleteWindowContextUpdate()
{
	if (!bContextUpdateInProgress)
	{
		return false;
	}

	const FInstancedStruct OldWindowData = CurrentWindowData;
	CurrentWindowData = TransitionTargetWindowData;
	TransitionTargetWindowData.Reset();
	bContextUpdateInProgress = false;

	// Capture the request that arrived in flight before notifying listeners. A request made by the
	// post-commit callback is newer and must win over this deferred request.
	FInstancedStruct DeferredPendingData;
	const bool bHadDeferredPendingData = bHasPendingWindowData;
	if (bHadDeferredPendingData)
	{
		DeferredPendingData = PendingWindowData;
		PendingWindowData.Reset();
		bHasPendingWindowData = false;
	}

	NativeOnWindowContextUpdated(OldWindowData, CurrentWindowData);

	if (bHadDeferredPendingData)
	{
		if (bContextUpdateInProgress || bHasPendingWindowData)
		{
			// A newer request was authored from the post-commit callback; discard the older deferred one.
			NativeOnUncommittedWindowDataDiscarded(DeferredPendingData);
		}
		else
		{
			RequestWindowContextUpdate(DeferredPendingData);
		}
	}

	return true;
}

void UGKitWindowWidget::RequestClose()
{
	DeactivateWidget();
}

void UGKitWindowWidget::RequestWindowAction(const FName Action)
{
	if (!Action.IsNone())
	{
		OnWindowActionRequested(Action);
	}
}

bool UGKitWindowWidget::RequestBack_Implementation()
{
	RequestClose();
	return true;
}

bool UGKitWindowWidget::RequestCancel_Implementation()
{
	return RequestBack();
}

bool UGKitWindowWidget::NativeOnHandleBackAction()
{
	return RequestBack();
}

void UGKitWindowWidget::NativeOnDeactivated()
{
	DiscardUncommittedContextData();
	CurrentWindowData.Reset();
	Super::NativeOnDeactivated();
}

void UGKitWindowWidget::NativeOnWindowDataInitialized(const FInstancedStruct& WindowData)
{
	OnWindowDataInitialized(WindowData);
}

bool UGKitWindowWidget::NativeOnWindowContextUpdateRequested(
	const FInstancedStruct& OldWindowData,
	const FInstancedStruct& NewWindowData)
{
	return OnWindowContextUpdateRequested(OldWindowData, NewWindowData);
}

void UGKitWindowWidget::NativeOnWindowContextUpdated(
	const FInstancedStruct&,
	const FInstancedStruct& NewWindowData)
{
	OnWindowContextUpdated(NewWindowData);
}

void UGKitWindowWidget::NativeOnUncommittedWindowDataDiscarded(const FInstancedStruct&)
{
}

bool UGKitWindowWidget::OnWindowContextUpdateRequested_Implementation(
	const FInstancedStruct&,
	const FInstancedStruct&)
{
	return false;
}

void UGKitWindowWidget::DiscardUncommittedContextData()
{
	if (bContextUpdateInProgress)
	{
		NativeOnUncommittedWindowDataDiscarded(TransitionTargetWindowData);
		TransitionTargetWindowData.Reset();
		bContextUpdateInProgress = false;
	}

	if (bHasPendingWindowData)
	{
		NativeOnUncommittedWindowDataDiscarded(PendingWindowData);
		PendingWindowData.Reset();
		bHasPendingWindowData = false;
	}
}
