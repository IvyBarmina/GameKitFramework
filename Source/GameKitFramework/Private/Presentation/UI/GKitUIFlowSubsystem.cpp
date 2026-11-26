#include "Presentation/UI/GKitUIFlowSubsystem.h"

#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "CommonActivatableWidget.h"
#include "CommonInputModeTypes.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Input/UIActionBindingHandle.h"
#include "Presentation/UI/GKitScreenRegistry.h"
#include "Presentation/UI/GKitUIRootWidget.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitUIFlow, Log, All);

namespace
{
bool IsStackRootContent(const UCommonActivatableWidgetStack* Stack, const UCommonActivatableWidget* Widget)
{
	return Stack && Widget && Widget == Stack->GetRootContent();
}
}

void UGKitUIFlowSubsystem::Deinitialize()
{
	if (!TemporaryHUDSuppressionOwners.IsEmpty())
	{
		if (UGKitUIRootWidget* Root = SuppressedHUDRoot.Get()) Root->SetGameplayHUDVisible(bHUDVisibleBeforeSuppression);
	}
	SuppressedHUDRoot.Reset();
	TemporaryHUDSuppressionOwners.Reset();
	TemporaryInputSuppressionOwners.Reset();
	UnbindStackDelegates();
	WindowStack.Reset();
	ModalStack.Reset();
	ActiveUIRoot.Reset();
	WidgetPolicies.Reset();
	WidgetRoutes.Reset();
	ScreenRegistry = nullptr;

	if (bWorldInteractionBlocked)
	{
		bWorldInteractionBlocked = false;
		OnWorldInteractionBlockingChanged.Broadcast(false);
	}

	Super::Deinitialize();
}

void UGKitUIFlowSubsystem::RegisterStacks(
	UCommonActivatableWidgetStack* InWindowStack,
	UCommonActivatableWidgetStack* InModalStack)
{
	if (!InWindowStack || !InModalStack)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow stacks were not registered: Window Stack and Modal Stack are both required."));
		return;
	}

	if (WindowStack.Get() == InWindowStack && ModalStack.Get() == InModalStack)
	{
		EnsureScreenRegistryLoaded();
		RefreshEffectivePolicy();
		return;
	}

	UnbindStackDelegates();
	WindowStack = InWindowStack;
	ModalStack = InModalStack;
	WidgetPolicies.Reset();
	WidgetRoutes.Reset();

	InWindowStack->OnDisplayedWidgetChanged().AddUObject(this, &UGKitUIFlowSubsystem::HandleDisplayedWidgetChanged);
	InModalStack->OnDisplayedWidgetChanged().AddUObject(this, &UGKitUIFlowSubsystem::HandleDisplayedWidgetChanged);

	// Stack registration is the explicit UI Flow initialization point. Route lookup also retries lazily
	// for callers that request a route before an authored root has registered its stacks.
	EnsureScreenRegistryLoaded();
	RefreshEffectivePolicy();
}

void UGKitUIFlowSubsystem::RegisterActiveUIRoot(UGKitUIRootWidget* InRoot)
{
	if (ActiveUIRoot.Get() == InRoot) return;
	if (UGKitUIRootWidget* PreviousRoot = SuppressedHUDRoot.Get())
		PreviousRoot->SetGameplayHUDVisible(bHUDVisibleBeforeSuppression);
	SuppressedHUDRoot.Reset();
	ActiveUIRoot = InRoot;
	if (InRoot && !TemporaryHUDSuppressionOwners.IsEmpty())
	{
		bHUDVisibleBeforeSuppression = InRoot->IsGameplayHUDVisible();
		SuppressedHUDRoot = InRoot;
		InRoot->SetGameplayHUDVisible(false);
	}
}

bool UGKitUIFlowSubsystem::HasNoActiveEntries() const
{
	const UCommonActivatableWidgetStack* Windows = WindowStack.Get();
	const UCommonActivatableWidgetStack* Modals = ModalStack.Get();
	return Windows && Modals && Windows->GetWidgetList().IsEmpty() && Modals->GetWidgetList().IsEmpty();
}

void UGKitUIFlowSubsystem::UnregisterStacks(
	UCommonActivatableWidgetStack* InWindowStack,
	UCommonActivatableWidgetStack* InModalStack)
{
	if (WindowStack.Get() != InWindowStack || ModalStack.Get() != InModalStack)
	{
		return;
	}

	UnbindStackDelegates();
	WindowStack.Reset();
	ModalStack.Reset();
	ActiveUIRoot.Reset();
	WidgetPolicies.Reset();
	WidgetRoutes.Reset();
	bGameplayInputAvailable = true;
	bApplicationInputAvailable = false;
	bPresentationInputSuppressed = false;
	RefreshEffectivePolicy();
}

bool UGKitUIFlowSubsystem::EnsureScreenRegistryLoaded()
{
	if (bScreenRegistryLoadAttempted)
	{
		return IsValid(ScreenRegistry);
	}

	bScreenRegistryLoadAttempted = true;
	UGKitApplicationConfig* ApplicationConfig = UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig();
	if (!IsValid(ApplicationConfig))
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow cannot load routes because the Default Application Config is unavailable."));
		return false;
	}

	if (ApplicationConfig->ScreenRegistry.IsNull())
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow has no Screen Registry assigned in the Default Application Config."));
		return false;
	}

	ScreenRegistry = ApplicationConfig->ScreenRegistry.LoadSynchronous();
	if (!IsValid(ScreenRegistry))
	{
		UE_LOG(LogGKitUIFlow, Error, TEXT("UI Flow failed to load Screen Registry '%s'."),
			*ApplicationConfig->ScreenRegistry.ToSoftObjectPath().ToString());
		return false;
	}

	return true;
}

bool UGKitUIFlowSubsystem::ResolveScreenRoute(const FGameplayTag& Route, FGKitScreenRoute& OutRoute)
{
	OutRoute = FGKitScreenRoute();
	if (!Route.IsValid())
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow ignored a screen request with an invalid Gameplay Tag."));
		return false;
	}

	if (!EnsureScreenRegistryLoaded())
	{
		return false;
	}

	if (!ScreenRegistry->FindRoute(Route, OutRoute))
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow has no route '%s' in the loaded Screen Registry."), *Route.ToString());
		return false;
	}

	return true;
}

UGKitWindowWidget* UGKitUIFlowSubsystem::OpenWindow(const FGKitWindowRequest& Request)
{
	FGKitScreenRoute Route;
	if (!ResolveScreenRoute(Request.Route, Route))
	{
		return nullptr;
	}

	if (Route.WindowClass.IsNull())
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Open Window ignored: route %s has no Window Class assigned."), *Request.Route.ToString());
		return nullptr;
	}

	const TSubclassOf<UGKitWindowWidget> WindowClass = Route.WindowClass.LoadSynchronous();
	if (!WindowClass)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Open Window ignored: route %s could not resolve its Window class."), *Request.Route.ToString());
		return nullptr;
	}

	const bool bTargetModalStack = Route.FlowLayer == EGKitUIFlowLayer::Modal;
	UCommonActivatableWidgetStack* TargetStack = bTargetModalStack ? ModalStack.Get() : WindowStack.Get();
	const TCHAR* StackLabel = bTargetModalStack ? TEXT("Modal Stack") : TEXT("Window Stack");
	if (!TargetStack)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Open Window ignored: %s is not registered by the authored UI Root."), StackLabel);
		return nullptr;
	}

	if (!Route.bAllowMultipleInstances && FindWindowByRoute(TargetStack, Request.Route))
	{
		// Open has no hidden replacement semantics. Context changes use UpdateWindowContext explicitly.
		return nullptr;
	}

	const FInstancedStruct WindowData = Request.WindowData;
	const TSubclassOf<UCommonActivatableWidget> CommonWidgetClass = WindowClass.Get();
	UGKitWindowWidget* AddedWidget = TargetStack->AddWidget<UGKitWindowWidget>(
		CommonWidgetClass,
		[this, WindowData, RouteTag = Request.Route, FlowPolicy = Route.FlowPolicy](UGKitWindowWidget& Widget)
		{
			WidgetPolicies.Add(&Widget, FlowPolicy);
			WidgetRoutes.Add(&Widget, RouteTag);
			Widget.InitializeWindow(WindowData);
		});

	if (!AddedWidget)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow failed to open route %s on %s."), *Request.Route.ToString(), StackLabel);
		return nullptr;
	}

	RefreshEffectivePolicy();
	return AddedWidget;
}

UGKitWindowWidget* UGKitUIFlowSubsystem::ToggleWindow(const FGKitWindowRequest& Request)
{
	FGKitScreenRoute Route;
	if (!ResolveScreenRoute(Request.Route, Route))
	{
		return nullptr;
	}

	if (Route.WindowClass.IsNull())
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Toggle Window ignored: route %s has no Window Class assigned."), *Request.Route.ToString());
		return nullptr;
	}

	const TSubclassOf<UGKitWindowWidget> WindowClass = Route.WindowClass.LoadSynchronous();
	if (!WindowClass)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Toggle Window ignored: route %s could not resolve its Window class."), *Request.Route.ToString());
		return nullptr;
	}

	UCommonActivatableWidgetStack* TargetStack = Route.FlowLayer == EGKitUIFlowLayer::Modal
		? ModalStack.Get()
		: WindowStack.Get();
	if (!TargetStack)
	{
		return nullptr;
	}

	if (Route.bAllowMultipleInstances)
	{
		UCommonActivatableWidget* ActiveWidget = TargetStack->GetActiveWidget();
		const FGameplayTag* ActiveRoute = ActiveWidget
			? WidgetRoutes.Find(TWeakObjectPtr<UCommonActivatableWidget>(ActiveWidget))
			: nullptr;

		if (ActiveRoute && *ActiveRoute == Request.Route)
		{
			if (UGKitWindowWidget* ActiveWindow = Cast<UGKitWindowWidget>(ActiveWidget))
			{
				ActiveWindow->RequestClose();
				RefreshEffectivePolicy();
			}
			return nullptr;
		}

		return OpenWindow(Request);
	}

	if (UGKitWindowWidget* ExistingWindow = FindWindowByRoute(TargetStack, Request.Route))
	{
		if (TargetStack->GetActiveWidget() == ExistingWindow)
		{
			ExistingWindow->RequestClose();
			RefreshEffectivePolicy();
		}

		// A single-instance route buried below another entry is left untouched.
		return nullptr;
	}

	return OpenWindow(Request);
}

bool UGKitUIFlowSubsystem::UpdateWindowContext(const FGKitWindowRequest& Request)
{
	FGKitScreenRoute Route;
	if (!ResolveScreenRoute(Request.Route, Route))
	{
		return false;
	}

	if (Route.WindowClass.IsNull())
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow Update Window Context ignored: route %s has no Window Class assigned."), *Request.Route.ToString());
		return false;
	}

	UCommonActivatableWidgetStack* TargetStack = Route.FlowLayer == EGKitUIFlowLayer::Modal
		? ModalStack.Get()
		: WindowStack.Get();
	if (!TargetStack)
	{
		return false;
	}

	UGKitWindowWidget* ExistingWindow = FindWindowByRoute(TargetStack, Request.Route);
	if (!ExistingWindow || TargetStack->GetActiveWidget() != ExistingWindow)
	{
		return false;
	}

	return ExistingWindow->RequestWindowContextUpdate(Request.WindowData);
}

UGKitWindowWidget* UGKitUIFlowSubsystem::FindWindowByRoute(
	UCommonActivatableWidgetStack* Stack,
	const FGameplayTag& Route) const
{
	if (!Stack || !Route.IsValid())
	{
		return nullptr;
	}

	const TArray<UCommonActivatableWidget*>& Widgets = Stack->GetWidgetList();
	for (int32 Index = Widgets.Num() - 1; Index >= 0; --Index)
	{
		UCommonActivatableWidget* Widget = Widgets[Index];
		if (!Widget)
		{
			continue;
		}

		const FGameplayTag* TrackedRoute = WidgetRoutes.Find(TWeakObjectPtr<UCommonActivatableWidget>(Widget));
		if (TrackedRoute && *TrackedRoute == Route)
		{
			return Cast<UGKitWindowWidget>(Widget);
		}
	}

	return nullptr;
}

bool UGKitUIFlowSubsystem::IsTrackedWidgetStillInFlow(UCommonActivatableWidget* Widget) const
{
	if (!Widget)
	{
		return false;
	}

	const auto StackContains = [Widget](const TWeakObjectPtr<UCommonActivatableWidgetStack>& StackPtr)
	{
		UCommonActivatableWidgetStack* Stack = StackPtr.Get();
		return Stack && Stack->GetWidgetList().Contains(Widget);
	};

	return StackContains(WindowStack) || StackContains(ModalStack);
}

UCommonActivatableWidget* UGKitUIFlowSubsystem::PushWindow(
	const TSubclassOf<UCommonActivatableWidget> WindowClass,
	const FGKitUIFlowPolicy Policy)
{
	return PushToStack(WindowStack.Get(), WindowClass, Policy, TEXT("Window Stack"));
}

UCommonActivatableWidget* UGKitUIFlowSubsystem::PushModal(
	const TSubclassOf<UCommonActivatableWidget> ModalClass,
	const FGKitUIFlowPolicy Policy)
{
	return PushToStack(ModalStack.Get(), ModalClass, Policy, TEXT("Modal Stack"));
}

bool UGKitUIFlowSubsystem::CloseTopWindow()
{
	return CloseTop(WindowStack.Get());
}

bool UGKitUIFlowSubsystem::CloseTopModal()
{
	return CloseTop(ModalStack.Get());
}

bool UGKitUIFlowSubsystem::RequestBack()
{
	if (UCommonActivatableWidget* ActiveModal = GetActiveModal())
	{
		if (!IsStackRootContent(ModalStack.Get(), ActiveModal))
		{
			return RequestBackFromTop(ModalStack.Get());
		}
	}

	if (UCommonActivatableWidget* ActiveWindow = GetActiveWindow())
	{
		if (!IsStackRootContent(WindowStack.Get(), ActiveWindow))
		{
			return RequestBackFromTop(WindowStack.Get());
		}
	}

	return false;
}

UCommonActivatableWidget* UGKitUIFlowSubsystem::GetActiveWindow() const
{
	return WindowStack.IsValid() ? WindowStack->GetActiveWidget() : nullptr;
}

bool UGKitUIFlowSubsystem::IsWindowRouteActive(const FGameplayTag Route) const
{
	UCommonActivatableWidget* ActiveWindow = GetActiveWindow();
	const FGameplayTag* ActiveRoute = ActiveWindow
		? WidgetRoutes.Find(TWeakObjectPtr<UCommonActivatableWidget>(ActiveWindow))
		: nullptr;
	return Route.IsValid() && ActiveRoute && *ActiveRoute == Route;
}

UCommonActivatableWidget* UGKitUIFlowSubsystem::GetActiveModal() const
{
	return ModalStack.IsValid() ? ModalStack->GetActiveWidget() : nullptr;
}

FGKitUIFlowPolicy UGKitUIFlowSubsystem::GetEffectivePolicy() const
{
	return bHasAppliedPolicy ? EffectivePolicy : ResolveEffectivePolicy();
}

UCommonActivatableWidget* UGKitUIFlowSubsystem::PushToStack(
	UCommonActivatableWidgetStack* Stack,
	const TSubclassOf<UCommonActivatableWidget> WidgetClass,
	const FGKitUIFlowPolicy& Policy,
	const TCHAR* StackLabel)
{
	if (!Stack)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow push ignored: %s is not registered by the authored UI Root."), StackLabel);
		return nullptr;
	}

	if (!WidgetClass)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow push ignored: no activatable widget class supplied for %s."), StackLabel);
		return nullptr;
	}

	UCommonActivatableWidget* AddedWidget = Stack->AddWidget<UCommonActivatableWidget>(
		WidgetClass,
		[this, Policy](UCommonActivatableWidget& Widget)
		{
			WidgetPolicies.Add(&Widget, Policy);
		});

	if (!AddedWidget)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow failed to push an activatable widget onto %s."), StackLabel);
		return nullptr;
	}

	// AddWidget normally notifies the display delegate synchronously; retain a fallback refresh.
	RefreshEffectivePolicy();
	return AddedWidget;
}

bool UGKitUIFlowSubsystem::CloseTop(UCommonActivatableWidgetStack* Stack)
{
	if (!Stack)
	{
		return false;
	}

	UCommonActivatableWidget* ActiveWidget = Stack->GetActiveWidget();
	if (!ActiveWidget || IsStackRootContent(Stack, ActiveWidget))
	{
		return false;
	}

	ActiveWidget->DeactivateWidget();
	WidgetPolicies.Remove(ActiveWidget);
	RefreshEffectivePolicy();
	return true;
}

bool UGKitUIFlowSubsystem::RequestBackFromTop(UCommonActivatableWidgetStack* Stack)
{
	if (!Stack)
	{
		return false;
	}

	UCommonActivatableWidget* ActiveWidget = Stack->GetActiveWidget();
	if (!ActiveWidget || IsStackRootContent(Stack, ActiveWidget))
	{
		return false;
	}

	if (UGKitWindowWidget* Window = Cast<UGKitWindowWidget>(ActiveWidget))
	{
		return Window->RequestBack();
	}

	// Generic pushed entries do not implement the Window contract; retain their close-on-Back behavior.
	return CloseTop(Stack);
}

FGKitUIFlowPolicy UGKitUIFlowSubsystem::ResolveEffectivePolicy() const
{
	if (UCommonActivatableWidget* ActiveModal = GetActiveModal())
	{
		if (!IsStackRootContent(ModalStack.Get(), ActiveModal))
		{
			if (const FGKitUIFlowPolicy* Policy = WidgetPolicies.Find(ActiveModal))
			{
				return *Policy;
			}

			// An entry bypassed UI Flow. Fail safe: modal UI keeps focus and blocks world interaction.
			return FGKitUIFlowPolicy();
		}
	}

	if (UCommonActivatableWidget* ActiveWindow = GetActiveWindow())
	{
		if (!IsStackRootContent(WindowStack.Get(), ActiveWindow))
		{
			if (const FGKitUIFlowPolicy* Policy = WidgetPolicies.Find(ActiveWindow))
			{
				return *Policy;
			}

			return FGKitUIFlowPolicy();
		}
	}

	return GameplayBaselinePolicy();
}

FGKitUIFlowPolicy UGKitUIFlowSubsystem::GameplayBaselinePolicy()
{
	// No active route restores normal gameplay input, rather than keeping an invisible UI entry.
	FGKitUIFlowPolicy Policy;
	Policy.InputMode = EGKitUIFlowInputMode::GameAndUI;
	Policy.bBlocksWorldInteraction = false;
	return Policy;
}

bool UGKitUIFlowSubsystem::HasActiveFlowEntry() const
{
	if (UCommonActivatableWidget* ActiveModal = GetActiveModal())
	{
		if (!IsStackRootContent(ModalStack.Get(), ActiveModal))
		{
			return true;
		}
	}

	if (UCommonActivatableWidget* ActiveWindow = GetActiveWindow())
	{
		if (!IsStackRootContent(WindowStack.Get(), ActiveWindow))
		{
			return true;
		}
	}

	return false;
}

void UGKitUIFlowSubsystem::RefreshEffectivePolicy()
{
	CleanupInvalidPolicies();
	CleanupInvalidRoutes();
	const bool bFlowEntryActive = HasActiveFlowEntry();
	const bool bHasActiveEntry = bFlowEntryActive || !bGameplayInputAvailable;
	FGKitUIFlowPolicy NewPolicy = ResolveEffectivePolicy();
	if (!bGameplayInputAvailable)
	{
		NewPolicy.InputMode = bApplicationInputAvailable && !HasActiveFlowEntry()
			? EGKitUIFlowInputMode::GameAndUI
			: EGKitUIFlowInputMode::UIOnly;
		NewPolicy.bBlocksWorldInteraction = true;
	}

	const bool bBlockingChanged = !bHasAppliedPolicy || bWorldInteractionBlocked != NewPolicy.bBlocksWorldInteraction;
	const bool bEffectivePolicyChanged = !bHasAppliedPolicy
		|| EffectivePolicy.InputMode != NewPolicy.InputMode
		|| EffectivePolicy.bBlocksWorldInteraction != NewPolicy.bBlocksWorldInteraction;
	const bool bFlowEntryStateChanged = !bHasAppliedFlowEntryState || bLastFlowEntryActive != bFlowEntryActive;

	EffectivePolicy = NewPolicy;
	bWorldInteractionBlocked = NewPolicy.bBlocksWorldInteraction;
	bHasAppliedPolicy = true;
	bLastFlowEntryActive = bFlowEntryActive;
	bHasAppliedFlowEntryState = true;

	ApplyInputPolicy(EffectivePolicy, bHasActiveEntry);
	if (bEffectivePolicyChanged || bFlowEntryStateChanged)
	{
		OnEffectivePolicyChanged.Broadcast(EffectivePolicy, bFlowEntryActive);
	}

	if (bBlockingChanged)
	{
		OnWorldInteractionBlockingChanged.Broadcast(bWorldInteractionBlocked);
	}
}

void UGKitUIFlowSubsystem::SetGameplayInputAvailable(const bool bAvailable, const bool bLoadingInputAvailable)
{
	bGameplayInputAvailable = bAvailable;
	bApplicationInputAvailable = bLoadingInputAvailable;
	RefreshEffectivePolicy();
}

void UGKitUIFlowSubsystem::SetPresentationInputSuppressed(const bool bSuppressed)
{
	if (bPresentationInputSuppressed == bSuppressed)
	{
		return;
	}

	bPresentationInputSuppressed = bSuppressed;
	RefreshEffectivePolicy();
}

void UGKitUIFlowSubsystem::SetTemporaryInputSuppressed(const FGuid PolicyOwner, const bool bSuppressed)
{
	if (!PolicyOwner.IsValid())
	{
		return;
	}
	const bool bChanged = bSuppressed
		? !TemporaryInputSuppressionOwners.Contains(PolicyOwner)
		: TemporaryInputSuppressionOwners.Contains(PolicyOwner);
	if (!bChanged)
	{
		return;
	}
	if (bSuppressed)
	{
		TemporaryInputSuppressionOwners.Add(PolicyOwner);
	}
	else
	{
		TemporaryInputSuppressionOwners.Remove(PolicyOwner);
	}
	RefreshEffectivePolicy();
}

void UGKitUIFlowSubsystem::ApplyInputPolicy(const FGKitUIFlowPolicy& Policy, const bool bHasActiveFlowEntry)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UCommonUIActionRouterBase* ActionRouter = LocalPlayer
		? LocalPlayer->GetSubsystem<UCommonUIActionRouterBase>()
		: nullptr;

	if (!ActionRouter)
	{
		UE_LOG(LogGKitUIFlow, Warning, TEXT("UI Flow could not apply input policy: CommonUI Action Router is unavailable for this LocalPlayer."));
		return;
	}

	if (bPresentationInputSuppressed || !TemporaryInputSuppressionOwners.IsEmpty())
	{
		FUIInputConfig InputConfig(ECommonInputMode::Game, EMouseCaptureMode::NoCapture, false);
		InputConfig.bIgnoreMoveInput = true;
		InputConfig.bIgnoreLookInput = true;
		ActionRouter->SetActiveUIInputConfig(InputConfig, this);
		return;
	}

	// Empty flow is gameplay: restore permanent viewport capture for mouse-backed input actions.
	if (!bHasActiveFlowEntry)
	{
		FUIInputConfig InputConfig(
			ECommonInputMode::Game,
			EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown,
			false);
		InputConfig.bIgnoreMoveInput = false;
		InputConfig.bIgnoreLookInput = false;
		ActionRouter->SetActiveUIInputConfig(InputConfig, this);
		return;
	}

	const bool bUIOnly = Policy.InputMode == EGKitUIFlowInputMode::UIOnly;
	FUIInputConfig InputConfig(
		bUIOnly ? ECommonInputMode::Menu : ECommonInputMode::All,
		bUIOnly ? EMouseCaptureMode::NoCapture : EMouseCaptureMode::CaptureDuringMouseDown,
		false);

	InputConfig.bIgnoreMoveInput = bUIOnly;
	InputConfig.bIgnoreLookInput = bUIOnly;
	ActionRouter->SetActiveUIInputConfig(InputConfig, this);
}

void UGKitUIFlowSubsystem::HandleDisplayedWidgetChanged(UCommonActivatableWidget*)
{
	RefreshEffectivePolicy();
}

void UGKitUIFlowSubsystem::UnbindStackDelegates()
{
	if (UCommonActivatableWidgetStack* Stack = WindowStack.Get())
	{
		Stack->OnDisplayedWidgetChanged().RemoveAll(this);
	}

	if (UCommonActivatableWidgetStack* Stack = ModalStack.Get())
	{
		Stack->OnDisplayedWidgetChanged().RemoveAll(this);
	}
}

void UGKitUIFlowSubsystem::CleanupInvalidPolicies()
{
	for (auto It = WidgetPolicies.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UGKitUIFlowSubsystem::CleanupInvalidRoutes()
{
	for (auto It = WidgetRoutes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !IsTrackedWidgetStillInFlow(It.Key().Get()))
		{
			It.RemoveCurrent();
		}
	}
}

void UGKitUIFlowSubsystem::SetTemporaryPresentationPolicy(const FGuid PolicyOwner, const bool bSuppressInput, const bool bHideHUD)
{
	if (!PolicyOwner.IsValid()) return;
	SetTemporaryInputSuppressed(PolicyOwner, bSuppressInput);
	const bool bWasHidden = !TemporaryHUDSuppressionOwners.IsEmpty();
	if (bHideHUD) TemporaryHUDSuppressionOwners.Add(PolicyOwner);
	else TemporaryHUDSuppressionOwners.Remove(PolicyOwner);
	const bool bHidden = !TemporaryHUDSuppressionOwners.IsEmpty();
	if (bWasHidden != bHidden)
	{
		if (bHidden)
		{
			if (UGKitUIRootWidget* Root = ActiveUIRoot.Get())
			{
				bHUDVisibleBeforeSuppression = Root->IsGameplayHUDVisible();
				SuppressedHUDRoot = Root;
				Root->SetGameplayHUDVisible(false);
			}
		}
		else
		{
			if (UGKitUIRootWidget* Root = SuppressedHUDRoot.Get()) Root->SetGameplayHUDVisible(bHUDVisibleBeforeSuppression);
			SuppressedHUDRoot.Reset();
		}
	}
}

void UGKitUIFlowSubsystem::ClearTemporaryPresentationPolicy(const FGuid PolicyOwner)
{
	SetTemporaryPresentationPolicy(PolicyOwner, false, false);
}
