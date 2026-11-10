#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
#include "GKitWindowWidget.generated.h"

UENUM(BlueprintType)
enum class EGKitUIFlowInputMode : uint8
{
	GameAndUI,
	UIOnly
};

/** Small presentation policy authored by one Window/Modal class. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitUIFlowPolicy
{
	GENERATED_BODY()

	/** How CommonUI routes input while this entry is the effective top layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Window|Flow")
	EGKitUIFlowInputMode InputMode = EGKitUIFlowInputMode::UIOnly;

	/** Whether ordinary world interaction should be disabled while this entry owns navigation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Window|Flow")
	bool bBlocksWorldInteraction = true;
};

/** Authored CommonUI destination for one Window/Modal entry. */
UENUM(BlueprintType)
enum class EGKitUIFlowLayer : uint8
{
	Window,
	Modal
};

/** Common typed data contract for a Window/Modal. CustomData remains designer-owned. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitWindowData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Window|Data")
	FInstancedStruct CustomData;
};

/** CommonUI widget contract for an authored GKit Window/Modal. */
UCLASS(BlueprintType, Blueprintable, Abstract)
class GAMEKITFRAMEWORK_API UGKitWindowWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	/** Called by UI Flow from the CommonUI instance-init callback, before activation. */
	void InitializeWindow(const FInstancedStruct& InWindowData);

	/** Starts/replaces the context of this already active Window without another activation cycle. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Window|Context")
	bool RequestWindowContextUpdate(const FInstancedStruct& NewWindowData);

	/** Completes the current context transition and commits its target WindowData. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Window|Context", meta=(DisplayName="Complete Window Context Update"))
	bool CompleteWindowContextUpdate();

	/** Local close: deactivate this entry and let its CommonUI stack restore the previous one. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Window|Navigation", meta=(DisplayName="Request Close"))
	void RequestClose();

	/** Semantic Back hook used by UI Flow and CommonUI Back handling. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="GKit|UI|Window|Navigation", meta=(DisplayName="Request Back"))
	bool RequestBack();
	virtual bool RequestBack_Implementation();

	/** Local Cancel hook. Default behavior delegates to RequestBack. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="GKit|UI|Window|Navigation", meta=(DisplayName="Request Cancel"))
	bool RequestCancel();
	virtual bool RequestCancel_Implementation();

	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Flow")
	EGKitUIFlowLayer GetFlowLayer() const { return FlowLayer; }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Flow")
	FGKitUIFlowPolicy GetFlowPolicy() const { return FlowPolicy; }

	/** Whether UI Flow may keep more than one instance of this authored route in its stack. */
	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Flow")
	bool AllowsMultipleInstances() const { return bAllowMultipleInstances; }

	/** Current committed typed WindowData. An invalid InstancedStruct means this Window has no data. */
	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Data")
	FInstancedStruct GetWindowData() const { return CurrentWindowData; }

	/** Designer-owned CustomData from the current FGKitWindowData-derived context, if present. */
	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Data", meta=(DisplayName="Get Window Custom Data"))
	FInstancedStruct GetWindowCustomData() const
	{
		const FGKitWindowData* WindowData = CurrentWindowData.GetPtr<FGKitWindowData>();
		return WindowData ? WindowData->CustomData : FInstancedStruct();
	}

	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Context")
	bool IsWindowContextUpdateInProgress() const { return bContextUpdateInProgress; }

	UFUNCTION(BlueprintPure, Category="GKit|UI|Window|Context")
	bool HasPendingWindowContextUpdate() const { return bHasPendingWindowData; }

	/** Blueprint initialization hook. WindowData is committed before CommonUI activation. */
	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Window|Data", meta=(DisplayName="On Window Data Initialized"))
	void OnWindowDataInitialized(const FInstancedStruct& WindowData);

	/** Return true only when an authored animation will explicitly call CompleteWindowContextUpdate. */
	UFUNCTION(BlueprintNativeEvent, Category="GKit|UI|Window|Context", meta=(DisplayName="On Window Context Update Requested"))
	bool OnWindowContextUpdateRequested(const FInstancedStruct& OldWindowData, const FInstancedStruct& NewWindowData);
	virtual bool OnWindowContextUpdateRequested_Implementation(const FInstancedStruct& OldWindowData, const FInstancedStruct& NewWindowData);

	/** Fired after NewWindowData has become the committed context. */
	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Window|Context", meta=(DisplayName="On Window Context Updated"))
	void OnWindowContextUpdated(const FInstancedStruct& WindowData);

protected:
	virtual bool NativeOnHandleBackAction() override;
	virtual void NativeOnDeactivated() override;

	/** Native feature seam called before the generic Blueprint initialization hook. */
	virtual void NativeOnWindowDataInitialized(const FInstancedStruct& WindowData);

	/** Native feature seam for a transition request. Return true to wait for explicit completion. */
	virtual bool NativeOnWindowContextUpdateRequested(const FInstancedStruct& OldWindowData, const FInstancedStruct& NewWindowData);

	/** Native feature seam called after a context target is committed. */
	virtual void NativeOnWindowContextUpdated(const FInstancedStruct& OldWindowData, const FInstancedStruct& NewWindowData);

	/** Called for context data that never became the committed context. */
	virtual void NativeOnUncommittedWindowDataDiscarded(const FInstancedStruct& WindowData);

	/** Authored destination stack. Window and Modal share one native widget contract. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit|UI|Window|Flow")
	EGKitUIFlowLayer FlowLayer = EGKitUIFlowLayer::Window;

	/** Authored input/world-interaction policy. UI Flow remains the runtime policy owner. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit|UI|Window|Flow")
	FGKitUIFlowPolicy FlowPolicy;

	/** Single-instance is the default. Repeated open requests can be idempotent. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit|UI|Window|Flow")
	bool bAllowMultipleInstances = false;

private:
	UPROPERTY(Transient)
	FInstancedStruct CurrentWindowData;

	UPROPERTY(Transient)
	FInstancedStruct TransitionTargetWindowData;

	UPROPERTY(Transient)
	FInstancedStruct PendingWindowData;

	bool bContextUpdateInProgress = false;
	bool bHasPendingWindowData = false;

	void DiscardUncommittedContextData();
};

/** Semantic Window request envelope. Route identifies a destination; WindowData carries typed context. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitWindowRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Window|Request")
	FGameplayTag Route;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Window|Request")
	FInstancedStruct WindowData;
};
