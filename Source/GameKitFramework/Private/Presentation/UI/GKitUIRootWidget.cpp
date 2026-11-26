#include "Presentation/UI/GKitUIRootWidget.h"

#include "Components/PanelWidget.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Presentation/UI/GKitCineShuttersWidget.h"
#include "Presentation/UI/GKitInteractionViewWidget.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"
#include "Gameplay/Interaction/GKitInteractorComponent.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Camera/GKitCameraDirector.h"
#include "Camera/CameraComponent.h"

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
		BindInteractionPawn(nullptr);
		BindInteractionCameraDirector(nullptr);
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
	BindInteractionCameraDirector(Cast<AGKitCameraDirector>(OwningPlayer ? OwningPlayer->PlayerCameraManager : nullptr));
	APawn* Pawn = OwningPlayer ? OwningPlayer->GetPawn() : nullptr;
	BindInteractionPawn(Pawn);
	ResolveInteractionSource(Pawn);
}

void UGKitUIRootWidget::BindInteractionCameraDirector(AGKitCameraDirector* Director)
{
	AGKitCameraDirector* PreviousDirector = InteractionCameraDirector.Get();
	if (PreviousDirector == Director)
	{
		return;
	}
	if (IsValid(PreviousDirector))
	{
		PreviousDirector->OnActiveCameraSourceChanged.RemoveDynamic(this, &ThisClass::HandleActiveCameraComponentChanged);
		PreviousDirector->OnCameraPossessionResolved.RemoveAll(this);
	}
	InteractionCameraDirector = IsValid(Director) ? Director : nullptr;
	if (IsValid(Director))
	{
		Director->OnActiveCameraSourceChanged.AddUniqueDynamic(this, &ThisClass::HandleActiveCameraComponentChanged);
		Director->OnCameraPossessionResolved.AddUObject(this, &ThisClass::HandleCameraPossessionResolved);
	}
}

void UGKitUIRootWidget::BindInteractionPawn(APawn* Pawn)
{
	APawn* PreviousPawn = InteractionPawn.Get();
	if (PreviousPawn == Pawn) return;
	if (IsValid(PreviousPawn))
	{
		PreviousPawn->ReceiveRestartedDelegate.RemoveDynamic(this, &ThisClass::HandleInteractionPawnRestarted);
	}
	InteractionPawn = IsValid(Pawn) ? Pawn : nullptr;
	if (IsValid(Pawn))
	{
		Pawn->ReceiveRestartedDelegate.AddUniqueDynamic(this, &ThisClass::HandleInteractionPawnRestarted);
	}
}

void UGKitUIRootWidget::ResolveInteractionSource(APawn* Pawn)
{
	TArray<UGKitInteractorComponent*> Candidates;
	if (IsValid(Pawn)) Pawn->GetComponents<UGKitInteractorComponent>(Candidates);
	UGKitInteractorComponent* Selected = IsValid(Pawn) ? Pawn->FindComponentByClass<UGKitInteractorComponent>() : nullptr;
	UE_LOG(LogGKitUIRoot, Log,
		TEXT("[ResolveInteractor][Frame=%llu] Pawn=%s CandidateCount=%d Selected=%s Existing=%s"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), Candidates.Num(),
		*GetNameSafe(Selected), *GetNameSafe(RegisteredInteractor.Get()));
	SetInteractionSource(Selected);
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

void UGKitUIRootWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	UE_LOG(LogGKitUIRoot, Log, TEXT("[PossessChanged][Frame=%llu] NewPawn=%s PreviousInteractor=%s"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(NewPawn), *GetNameSafe(RegisteredInteractor.Get()));
	if (!IsValid(NewPawn) && IsValid(OldPawn))
	{
		// Keep the existing Interactor bound. The Director confirms a real loss before POV;
		// same-Pawn restart is resolved by HandleInteractionPawnRestarted without UI teardown.
		BindInteractionPawn(OldPawn);
		return;
	}
	BindInteractionPawn(NewPawn);
	ResolveInteractionSource(NewPawn);
}

void UGKitUIRootWidget::HandleActiveCameraComponentChanged(AActor*, UCameraComponent* CameraComponent)
{
	APlayerController* OwningPlayer = InteractionOwningPlayer.Get();
	if (IsValid(CameraComponent) || !IsValid(OwningPlayer) || IsValid(OwningPlayer->GetPawn()))
	{
		return;
	}
	UE_LOG(LogGKitUIRoot, Log, TEXT("[PossessionLossConfirmed][Frame=%llu] Camera source cleared without a possessed Pawn; clearing Interactor presentation source"),
		static_cast<unsigned long long>(GFrameCounter));
	BindInteractionPawn(nullptr);
	ResolveInteractionSource(nullptr);
}

void UGKitUIRootWidget::HandleCameraPossessionResolved(APawn* PossessedPawn)
{
	APlayerController* OwningPlayer = InteractionOwningPlayer.Get();
	if (!IsValid(OwningPlayer) || OwningPlayer->GetPawn() != PossessedPawn)
	{
		return;
	}
	BindInteractionPawn(PossessedPawn);
	ResolveInteractionSource(PossessedPawn);
}

void UGKitUIRootWidget::HandleInteractionPawnRestarted(APawn* Pawn)
{
	APlayerController* OwningPlayer = InteractionOwningPlayer.Get();
	if (Pawn != InteractionPawn.Get() || !IsValid(OwningPlayer) || OwningPlayer->GetPawn() != Pawn
		|| Pawn->GetController() != OwningPlayer) return;
	ResolveInteractionSource(Pawn);
	RefreshInteractionPresentation();
	const FGKitInteractionPresentationData Presentation = RegisteredInteractor.IsValid()
		? RegisteredInteractor->GetPresentationData() : FGKitInteractionPresentationData();
	UE_LOG(LogGKitUIRoot, Log,
		TEXT("[PawnRestarted][Frame=%llu] Pawn=%s Interactor=%s ShowName=%d Name=%s ShowPrimary=%d Primary=%s ShowSecondary=%d Secondary=%s"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(RegisteredInteractor.Get()),
		Presentation.bShowDisplayName, *Presentation.DisplayName.ToString(), Presentation.bShowPrimary, *Presentation.PrimaryLabel.ToString(),
		Presentation.bShowSecondary, *Presentation.SecondaryLabel.ToString());
}

void UGKitUIRootWidget::HandleInteractionPresentationChanged(const FGKitInteractionPresentationData Presentation)
{
	UE_LOG(LogGKitUIRoot, Log,
		TEXT("[InteractionPresentationChanged][Frame=%llu] Interactor=%s View=%s ShowName=%d Name=%s ShowPrimary=%d Primary=%s ShowSecondary=%d Secondary=%s"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(RegisteredInteractor.Get()), *GetNameSafe(InteractionView),
		Presentation.bShowDisplayName, *Presentation.DisplayName.ToString(), Presentation.bShowPrimary, *Presentation.PrimaryLabel.ToString(),
		Presentation.bShowSecondary, *Presentation.SecondaryLabel.ToString());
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
	bGameplayHUDVisible = bVisible;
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
	BindInteractionPawn(nullptr);
	if (APlayerController* OwningPlayer = InteractionOwningPlayer.Get())
	{
		OwningPlayer->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	BindInteractionCameraDirector(nullptr);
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
