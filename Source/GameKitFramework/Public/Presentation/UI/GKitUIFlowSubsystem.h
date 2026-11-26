#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Presentation/UI/GKitScreenRegistry.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "GKitUIFlowSubsystem.generated.h"

class UCommonActivatableWidget;
class UCommonActivatableWidgetStack;
class UGKitUIRootWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitWorldInteractionBlockingChangedSignature, bool, bBlocked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGKitEffectiveUIFlowPolicyChangedSignature, FGKitUIFlowPolicy, Policy, bool, bHasActiveFlowEntry);

/** Local-player CommonUI routing, navigation, active-window tracking, and effective input policy. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitUIFlowSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Registers the Window and Modal stacks authored by the UI Root. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Stacks")
	void RegisterStacks(UCommonActivatableWidgetStack* InWindowStack, UCommonActivatableWidgetStack* InModalStack);

	/** Removes the exact stack pair previously registered by the UI Root. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Stacks")
	void UnregisterStacks(UCommonActivatableWidgetStack* InWindowStack, UCommonActivatableWidgetStack* InModalStack);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Stacks")
	bool HasRegisteredStacks() const { return WindowStack.IsValid() && ModalStack.IsValid(); }

	/** Returns the authored UI Root that registered the currently active stacks. */
	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Root", meta=(DisplayName="Get Active UI Root"))
	UGKitUIRootWidget* GetActiveUIRoot() const { return ActiveUIRoot.Get(); }

	/** True only for an active routed Window/Modal entry, excluding permanent Stack root content. */
	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Windows")
	bool HasActiveFlowEntry() const;

	/** True only when both registered stacks have no entries, including entries transitioning out. */
	bool HasNoActiveEntries() const;

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Windows", meta=(DisplayName="Open Window Request"))
	UGKitWindowWidget* OpenWindow(const FGKitWindowRequest& Request);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Windows", meta=(DisplayName="Toggle Window Request"))
	UGKitWindowWidget* ToggleWindow(const FGKitWindowRequest& Request);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Windows", meta=(DisplayName="Update Window Context Request"))
	bool UpdateWindowContext(const FGKitWindowRequest& Request);

	/** Generic push seam for CommonUI entries that do not use a semantic screen route. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Windows")
	UCommonActivatableWidget* PushWindow(TSubclassOf<UCommonActivatableWidget> WindowClass, FGKitUIFlowPolicy Policy);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Modals")
	UCommonActivatableWidget* PushModal(TSubclassOf<UCommonActivatableWidget> ModalClass, FGKitUIFlowPolicy Policy);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Windows")
	bool CloseTopWindow();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Modals")
	bool CloseTopModal();

	/** Sends Back to the top Modal first, then the top Window. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Flow|Navigation")
	bool RequestBack();

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Windows")
	UCommonActivatableWidget* GetActiveWindow() const;

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Windows")
	bool IsWindowRouteActive(FGameplayTag Route) const;

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Modals")
	UCommonActivatableWidget* GetActiveModal() const;

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Policy")
	FGKitUIFlowPolicy GetEffectivePolicy() const;

	UFUNCTION(BlueprintPure, Category="GKit|UI|Flow|Policy")
	bool IsWorldInteractionBlocked() const { return bWorldInteractionBlocked; }

	/** Loading may permit controller-bound input while keeping world interaction blocked. */
	void SetGameplayInputAvailable(bool bAvailable, bool bLoadingInputAvailable = false);

	/** Suppresses CommonUI routing while a temporary presentation owns local input. */
	void SetPresentationInputSuppressed(bool bSuppressed);
	/** Owner-scoped suppression used by temporary camera focus/cinematics. */
	void SetTemporaryInputSuppressed(FGuid PolicyOwner, bool bSuppressed);
	/** UIFlow owns temporary presentation suppression, independently for each caller. */
	void SetTemporaryPresentationPolicy(FGuid PolicyOwner, bool bSuppressInput, bool bHideHUD);
	void ClearTemporaryPresentationPolicy(FGuid PolicyOwner);

	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Flow|Policy")
	FGKitWorldInteractionBlockingChangedSignature OnWorldInteractionBlockingChanged;

	/** Notifies the local Input Router when the authored effective policy or active-flow state changes. */
	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Flow|Policy")
	FGKitEffectiveUIFlowPolicyChangedSignature OnEffectivePolicyChanged;

private:
	friend class UGKitUIRootWidget;
	void RegisterActiveUIRoot(UGKitUIRootWidget* InRoot);

	TWeakObjectPtr<UCommonActivatableWidgetStack> WindowStack;
	TWeakObjectPtr<UCommonActivatableWidgetStack> ModalStack;
	TWeakObjectPtr<UGKitUIRootWidget> ActiveUIRoot;
	TMap<TWeakObjectPtr<UCommonActivatableWidget>, FGKitUIFlowPolicy> WidgetPolicies;
	TMap<TWeakObjectPtr<UCommonActivatableWidget>, FGameplayTag> WidgetRoutes;

	UPROPERTY(Transient)
	TObjectPtr<UGKitScreenRegistry> ScreenRegistry;

	FGKitUIFlowPolicy EffectivePolicy;
	bool bWorldInteractionBlocked = false;
	bool bHasAppliedPolicy = false;
	bool bLastFlowEntryActive = false;
	bool bHasAppliedFlowEntryState = false;
	bool bGameplayInputAvailable = true;
	bool bApplicationInputAvailable = false;
	bool bPresentationInputSuppressed = false;
	TSet<FGuid> TemporaryInputSuppressionOwners;
	TSet<FGuid> TemporaryHUDSuppressionOwners;
	TWeakObjectPtr<UGKitUIRootWidget> SuppressedHUDRoot;
	bool bHUDVisibleBeforeSuppression = true;
	bool bScreenRegistryLoadAttempted = false;

	UCommonActivatableWidget* PushToStack(
		UCommonActivatableWidgetStack* Stack,
		TSubclassOf<UCommonActivatableWidget> WidgetClass,
		const FGKitUIFlowPolicy& Policy,
		const TCHAR* StackLabel);

	bool EnsureScreenRegistryLoaded();
	bool ResolveScreenRoute(const FGameplayTag& Route, FGKitScreenRoute& OutRoute);
	UGKitWindowWidget* FindWindowByRoute(UCommonActivatableWidgetStack* Stack, const FGameplayTag& Route) const;
	bool IsTrackedWidgetStillInFlow(UCommonActivatableWidget* Widget) const;

	bool CloseTop(UCommonActivatableWidgetStack* Stack);
	bool RequestBackFromTop(UCommonActivatableWidgetStack* Stack);
	FGKitUIFlowPolicy ResolveEffectivePolicy() const;
	static FGKitUIFlowPolicy GameplayBaselinePolicy();
	void RefreshEffectivePolicy();
	void ApplyInputPolicy(const FGKitUIFlowPolicy& Policy, bool bHasActiveFlowEntry);
	void HandleDisplayedWidgetChanged(UCommonActivatableWidget* DisplayedWidget);
	void UnbindStackDelegates();
	void CleanupInvalidPolicies();
	void CleanupInvalidRoutes();
};
