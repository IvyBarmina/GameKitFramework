#include "Presentation/UI/GKitUIRootWidget.h"

#include "Components/PanelWidget.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Presentation/UI/GKitCineShuttersWidget.h"
#include "Presentation/UI/GKitInteractionViewWidget.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"
#include "Gameplay/Interaction/GKitInteractorComponent.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitUIRoot, Log, All);

void UGKitUIRootWidget::RegisterFlowStacks(UCommonActivatableWidgetStack* InWindowStack, UCommonActivatableWidgetStack* InModalStack)
{
	APlayerController* PlayerController = GetOwningPlayer();
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	UGKitUIFlowSubsystem* Flow = LocalPlayer ? LocalPlayer->GetSubsystem<UGKitUIFlowSubsystem>() : nullptr;
	if (!Flow || !InWindowStack || !InModalStack)
	{
		UE_LOG(LogGKitUIRoot, Warning, TEXT("UI Root requires a local UI Flow and both authored Window/Modal stacks."));
		return;
	}
	if (UGKitUIFlowSubsystem* PreviousFlow = RegisteredFlow.Get(); PreviousFlow && PreviousFlow != Flow)
		PreviousFlow->UnregisterStacks(RegisteredWindowStack, RegisteredModalStack);
	RegisteredFlow = Flow;
	RegisteredWindowStack = InWindowStack;
	RegisteredModalStack = InModalStack;
	Flow->RegisterStacks(RegisteredWindowStack, RegisteredModalStack);
	Flow->RegisterActiveUIRoot(this);
}

bool UGKitUIRootWidget::HandleUnhandledBackAction()
{
	if (const UGKitUIFlowSubsystem* Flow = RegisteredFlow.Get(); !Flow || !Flow->HasNoActiveEntries())
	{
		return false;
	}

	OnBackRequestedWithNoActiveEntries();
	return true;
}

void UGKitUIRootWidget::RegisterHUDLayer(UPanelWidget* InLayer) { HUDLayer = InLayer; }

void UGKitUIRootWidget::RegisterInteractionView(UGKitInteractionViewWidget* InInteractionView)
{
	InteractionView = InInteractionView;
	APlayerController* OwningPlayer = GetOwningPlayer();
	if (!InInteractionView)
	{
		SetInteractionSource(nullptr);
		if (APlayerController* PreviousPlayer = InteractionOwningPlayer.Get())
		{
			PreviousPlayer->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		}
		InteractionOwningPlayer.Reset();
		return;
	}
	if (InteractionOwningPlayer.Get() != OwningPlayer)
	{
		if (APlayerController* PreviousPlayer = InteractionOwningPlayer.Get())
		{
			PreviousPlayer->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		}
		InteractionOwningPlayer = OwningPlayer;
		if (OwningPlayer)
		{
			OwningPlayer->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		}
	}
	ResolveInteractionSource(OwningPlayer ? OwningPlayer->GetPawn() : nullptr);
}

void UGKitUIRootWidget::ResolveInteractionSource(APawn* Pawn)
{
	SetInteractionSource(Pawn ? Pawn->FindComponentByClass<UGKitInteractorComponent>() : nullptr);
}

void UGKitUIRootWidget::SetInteractionSource(UGKitInteractorComponent* InInteractor)
{
	if (UGKitInteractorComponent* PreviousInteractor = RegisteredInteractor.Get())
	{
		if (PreviousInteractor == InInteractor)
		{
			RefreshInteractionPresentation();
			return;
		}
		PreviousInteractor->OnPresentationDataChanged.RemoveDynamic(this, &ThisClass::HandleInteractionPresentationChanged);
	}
	RegisteredInteractor = InInteractor;
	if (InInteractor)
	{
		InInteractor->OnPresentationDataChanged.AddUniqueDynamic(this, &ThisClass::HandleInteractionPresentationChanged);
	}
	RefreshInteractionPresentation();
}

void UGKitUIRootWidget::HandlePossessedPawnChanged(APawn*, APawn* NewPawn)
{
	ResolveInteractionSource(NewPawn);
}

void UGKitUIRootWidget::HandleInteractionPresentationChanged(const FGKitInteractionPresentationData)
{
	RefreshInteractionPresentation();
}

void UGKitUIRootWidget::RefreshInteractionPresentation()
{
	if (InteractionView)
	{
		const UGKitInteractorComponent* Interactor = RegisteredInteractor.Get();
		InteractionView->SetInteractionViewData(Interactor ? Interactor->GetPresentationData() : FGKitInteractionPresentationData());
	}
}

void UGKitUIRootWidget::RegisterWorldOverlayLayer(UPanelWidget* InLayer) { WorldOverlayLayer = InLayer; }
void UGKitUIRootWidget::RegisterPersistentOverlayLayer(UPanelWidget* InLayer) { PersistentOverlayLayer = InLayer; }

void UGKitUIRootWidget::SetGameplayHUDVisible(const bool bVisible)
{
	OnGameplayHUDVisibilityChanged(bVisible);
}

void UGKitUIRootWidget::RegisterNotificationHost(UPanelWidget* InHost, TSubclassOf<UGKitNotificationViewWidget> InViewClass)
{
	NotificationHost = InHost;
	NotificationViewClass = InViewClass;
	PumpNotificationQueue();
}

void UGKitUIRootWidget::EnqueueNotification(const FGKitNotificationRequest& Request)
{
	TryEnqueueNotification(Request);
}

bool UGKitUIRootWidget::TryEnqueueNotification(const FGKitNotificationRequest& Request)
{
	if (bRootTearingDown) return false;
	PendingNotifications.Add(Request);
	PumpNotificationQueue();
	return true;
}

void UGKitUIRootWidget::PresentTutorialHint(const FText& Hint)
{
	if (!bRootTearingDown) OnTutorialHintRequested(Hint);
}

void UGKitUIRootWidget::PresentConditionBark(const FText& Bark)
{
	if (!bRootTearingDown) OnConditionBarkRequested(Bark);
}

bool UGKitUIRootWidget::PresentInteractionView(const FGKitInteractionPresentationData& Data)
{
	if (bRootTearingDown || !InteractionView) return false;
	InteractionView->SetInteractionViewData(Data);
	return true;
}

void UGKitUIRootWidget::RegisterCineShutters(UGKitCineShuttersWidget* InCineShutters)
{
	if (CineShuttersWidget && CineShuttersWidget != InCineShutters) CineShuttersWidget->CancelActiveShutters();
	CineShuttersWidget = InCineShutters;
}

void UGKitUIRootWidget::NativeDestruct()
{
	bRootTearingDown = true;
	if (CineShuttersWidget) CineShuttersWidget->CancelActiveShutters();
	CineShuttersWidget = nullptr;
	if (UGKitInteractorComponent* Interactor = RegisteredInteractor.Get())
	{
		Interactor->OnPresentationDataChanged.RemoveDynamic(this, &ThisClass::HandleInteractionPresentationChanged);
	}
	RegisteredInteractor.Reset();
	if (APlayerController* OwningPlayer = InteractionOwningPlayer.Get())
	{
		OwningPlayer->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	InteractionOwningPlayer.Reset();
	InteractionView = nullptr;
	if (UGKitUIFlowSubsystem* Flow = RegisteredFlow.Get()) Flow->UnregisterStacks(RegisteredWindowStack, RegisteredModalStack);
	RegisteredFlow.Reset();
	RegisteredWindowStack = nullptr;
	RegisteredModalStack = nullptr;
	for (UGKitNotificationViewWidget* View : ActiveNotificationViews)
	{
		if (!View) continue;
		View->OnPresentationFinished.RemoveAll(this);
		View->RemoveFromParent();
	}
	ActiveNotificationViews.Reset();
	PendingNotifications.Reset();
	NotificationHost = nullptr;
	NotificationViewClass = nullptr;
	HUDLayer = nullptr;
	WorldOverlayLayer = nullptr;
	PersistentOverlayLayer = nullptr;
	Super::NativeDestruct();
}

void UGKitUIRootWidget::PumpNotificationQueue()
{
	ActiveNotificationViews.RemoveAll([](const TObjectPtr<UGKitNotificationViewWidget>& View) { return !IsValid(View); });
	APlayerController* PlayerController = GetOwningPlayer();
	if (!NotificationHost || !NotificationViewClass || !PlayerController || bRootTearingDown) return;
	const int32 Limit = FMath::Max(1, MaxConcurrentNotifications);
	while (!PendingNotifications.IsEmpty() && ActiveNotificationViews.Num() < Limit)
	{
		UGKitNotificationViewWidget* View = CreateWidget<UGKitNotificationViewWidget>(PlayerController, NotificationViewClass);
		if (!View || !NotificationHost->AddChild(View))
		{
			if (View) View->RemoveFromParent();
			return;
		}
		const FGKitNotificationRequest Request = PendingNotifications[0];
		PendingNotifications.RemoveAt(0);
		View->OnPresentationFinished.AddUObject(this, &UGKitUIRootWidget::HandleNotificationFinished);
		ActiveNotificationViews.Add(View);
		View->PresentNotification(Request);
	}
}

void UGKitUIRootWidget::HandleNotificationFinished(UGKitNotificationViewWidget* FinishedView)
{
	if (!FinishedView) return;
	FinishedView->OnPresentationFinished.RemoveAll(this);
	ActiveNotificationViews.Remove(FinishedView);
	FinishedView->RemoveFromParent();
	PumpNotificationQueue();
}
