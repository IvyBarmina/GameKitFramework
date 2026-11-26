#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "Presentation/UI/GKitNotificationViewWidget.h"
#include "GKitUIRootWidget.generated.h"

class UCommonActivatableWidgetStack;
class UCameraComponent;
class UPanelWidget;
class APawn;
class APlayerController;
class UGKitInteractionViewWidget;
class UGKitInteractorComponent;
class UGKitCineShuttersWidget;
class UGKitUIFlowSubsystem;
class AGKitCameraDirector;

/** Blueprint-authored UI composition. Runtime owns only registration and transient notification scheduling. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitUIRootWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Flow", meta=(DisplayName="Register Flow Stacks"))
	void RegisterFlowStacks(UCommonActivatableWidgetStack* InWindowStack, UCommonActivatableWidgetStack* InModalStack);

	/** Handles an Enhanced Input Back action that CommonUI did not consume. The Blueprint event is raised only when both Flow stacks are empty. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Navigation", meta=(DisplayName="Handle Unhandled Back Action"))
	bool HandleUnhandledBackAction();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Layers")
	void RegisterHUDLayer(UPanelWidget* InLayer);

	/** Authored Gameplay Root seam: pass its concrete view; the Root resolves and tracks the local Pawn Interactor. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Interaction", meta=(DisplayName="Register Interaction View"))
	void RegisterInteractionView(UGKitInteractionViewWidget* InInteractionView);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Layers")
	void RegisterWorldOverlayLayer(UPanelWidget* InLayer);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Layers")
	void RegisterPersistentOverlayLayer(UPanelWidget* InLayer);

	/** Announces gameplay HUD visibility intent to the authored Root so it can play its own transition. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|HUD", meta=(DisplayName="Set Gameplay HUD Visible"))
	void SetGameplayHUDVisible(bool bVisible);
	/** Last visibility intent announced through SetGameplayHUDVisible. */
	bool IsGameplayHUDVisible() const { return bGameplayHUDVisible; }

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Notifications", meta=(DisplayName="Register Notification Host"))
	void RegisterNotificationHost(UPanelWidget* InHost, TSubclassOf<UGKitNotificationViewWidget> InViewClass);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Notifications", meta=(DisplayName="Enqueue Notification"))
	void EnqueueNotification(const FGKitNotificationRequest& Request);

	/** Native acceptance result for the GameInstance Presentation facade. */
	bool TryEnqueueNotification(const FGKitNotificationRequest& Request);

	/** Forwards a generic tutorial hint to the authored Root; the Root Blueprint owns its presentation. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Presentation")
	void PresentTutorialHint(const FText& Hint);

	/** Forwards a generic condition bark to the authored Root; the Root Blueprint owns its presentation. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Presentation")
	void PresentConditionBark(const FText& Bark);

	/** Updates the registered Interaction View immediately. Interactor updates remain its normal data source. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Interaction", meta=(DisplayName="Present Interaction View Data"))
	bool PresentInteractionView(const FGKitInteractionPresentationData& Data);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root|Screen Effects")
	void RegisterCineShutters(UGKitCineShuttersWidget* InCineShutters);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root|Layers")
	UPanelWidget* GetHUDLayer() const { return HUDLayer; }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root|Layers")
	UPanelWidget* GetWorldOverlayLayer() const { return WorldOverlayLayer; }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root|Layers")
	UPanelWidget* GetPersistentOverlayLayer() const { return PersistentOverlayLayer; }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root|Notifications")
	int32 GetQueuedNotificationCount() const { return PendingNotifications.Num(); }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root|Notifications")
	int32 GetActiveNotificationCount() const { return ActiveNotificationViews.Num(); }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit|UI|Root|Notifications", meta=(ClampMin="1", UIMin="1"))
	int32 MaxConcurrentNotifications = 2;

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Root|HUD")
	void OnGameplayHUDVisibilityChanged(bool bVisible);

	/** Root-specific behavior for Back when no Window or Modal is open. Implement this in the authored Root Blueprint. */
	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Root|Navigation")
	void OnBackRequestedWithNoActiveEntries();

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Root|Presentation")
	void OnTutorialHintRequested(const FText& Hint);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Root|Presentation")
	void OnConditionBarkRequested(const FText& Bark);

protected:
	virtual void NativeDestruct() override;

private:
	TWeakObjectPtr<UGKitUIFlowSubsystem> RegisteredFlow;
	UPROPERTY(Transient) TObjectPtr<UCommonActivatableWidgetStack> RegisteredWindowStack = nullptr;
	UPROPERTY(Transient) TObjectPtr<UCommonActivatableWidgetStack> RegisteredModalStack = nullptr;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> HUDLayer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> WorldOverlayLayer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> PersistentOverlayLayer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> NotificationHost = nullptr;
	UPROPERTY(Transient) TSubclassOf<UGKitNotificationViewWidget> NotificationViewClass;
	UPROPERTY(Transient) TObjectPtr<UGKitCineShuttersWidget> CineShuttersWidget = nullptr;
	UPROPERTY(Transient) TArray<TObjectPtr<UGKitNotificationViewWidget>> ActiveNotificationViews;
	TArray<FGKitNotificationRequest> PendingNotifications;
	bool bRootTearingDown = false;
	bool bGameplayHUDVisible = true;

	void PumpNotificationQueue();
	void HandleNotificationFinished(UGKitNotificationViewWidget* FinishedView);
	void ResolveInteractionSource(APawn* Pawn);
	void BindInteractionPawn(APawn* Pawn);
	void SetInteractionSource(UGKitInteractorComponent* InInteractor);
	void BindInteractionCameraDirector(AGKitCameraDirector* Director);
	void HandleCameraPossessionResolved(APawn* PossessedPawn);
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION()
	void HandleActiveCameraComponentChanged(AActor* Source, UCameraComponent* CameraComponent);
	UFUNCTION()
	void HandleInteractionPawnRestarted(APawn* Pawn);
	UFUNCTION()
	void HandleInteractionPresentationChanged(FGKitInteractionPresentationData PresentationData);
	void RefreshInteractionPresentation();
	TWeakObjectPtr<APlayerController> InteractionOwningPlayer;
	TWeakObjectPtr<AGKitCameraDirector> InteractionCameraDirector;
	TWeakObjectPtr<APawn> InteractionPawn;
	TWeakObjectPtr<UGKitInteractorComponent> RegisteredInteractor;
	UPROPERTY(Transient) TObjectPtr<UGKitInteractionViewWidget> InteractionView = nullptr;
};
