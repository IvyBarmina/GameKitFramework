#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "GKitInteractorComponent.generated.h"

class APlayerController;
class UEnhancedInputComponent;
class UGKitInputProfile;
class UGKitInputRouterComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGKitInteractionTargetChangedSignature, AActor*, Target, FText, PrimaryLabel, FText, SecondaryLabel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionFocusChangedSignature, AActor*, Target, FText, DisplayName, bool, bFocusVisible, bool, bRemoteAvailable);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionExecutedSignature, AActor*, Target, EGKitInteractionSlot, Slot, FGameplayTag, ActionTag, bool, bSucceeded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionInputReleasedSignature, AActor*, Target, EGKitInteractionSlot, Slot, EGKitInteractionInputSource, InputSource, bool, bCancelled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractionPresentationChangedSignature, FGKitInteractionPresentationData, PresentationData);

/** Reusable interaction capability for a Pawn, NPC, vehicle, or other composed Actor. */
UCLASS(ClassGroup=(GKit), BlueprintType, meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitInteractorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitInteractorComponent();

	/** Authoring/master gate. UIFlow input availability is applied separately by the GKit Input Router. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit|Interaction")
	bool bInteractionEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction|Proximity")
	bool bProximityEnabled = true;

	/** Broad-phase overlap radius. Object Proximity and per-action RequiredRange remain separate limits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction|Proximity", meta=(ClampMin="0.0"))
	float ProximityRadius = 500.0f;

	/** Optional origin component; Actor Location is used when the reference is unset or invalid. */
	UPROPERTY(EditAnywhere, Category="GKit|Interaction|Proximity")
	FComponentReference InteractionOrigin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction", meta=(ClampMin="0.01"))
	float RefreshInterval = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit|Interaction|Pointer")
	bool bPointerTargetingEnabled = true;

	/** Binds this component's direct/cursor Press and Release endpoints from the active GKit Input Profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction|Input")
	bool bBindProfileInteractionActions = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction|Pointer", meta=(ClampMin="100.0"))
	float PointerTraceDistance = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction|Pointer")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractionTargetChangedSignature OnTargetChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractionFocusChangedSignature OnFocusChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractionExecutedSignature OnInteractionExecuted;

	/** Fires when a tracked direct/cursor input lane is released or canceled by a gate/lifecycle change. */
	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Input")
	FGKitInteractionInputReleasedSignature OnInteractionInputReleased;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Presentation")
	FGKitInteractionPresentationChangedSignature OnPresentationDataChanged;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Targeting")
	void SetTargetingCandidate(AActor* Candidate);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Targeting")
	void ClearTargetingCandidate();

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Targeting")
	AActor* GetTargetingCandidate() const { return TargetingCandidate.Get(); }

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Targeting")
	void SetPointerController(APlayerController* Controller);

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Targeting")
	APlayerController* GetPointerController() const { return PointerController.Get(); }

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Targeting")
	void SetPointerTargetingEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction")
	void SetInteractionEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category="GKit|Interaction")
	bool IsInteractionEnabled() const;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction")
	void RefreshNow();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	bool ExecutePrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	bool ExecuteSecondary();

	/** Cursor operations sample GetHitResultUnderCursor at execution time and never use proximity fallback. */
	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	bool ExecuteCursorPrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	bool ExecuteCursorSecondary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	bool ExecuteSlot(EGKitInteractionSlot Slot);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Remote")
	bool ExecuteRemoteSlot(EGKitInteractionSlot Slot);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Remote")
	bool ExecuteRemote();

	/** Canonical Enhanced Input endpoints. Release events preserve the direct/cursor lane independently. */
	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	bool PressPrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	void ReleasePrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	bool PressSecondary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Input")
	void ReleaseSecondary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	bool PressCursorPrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	void ReleaseCursorPrimary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	bool PressCursorSecondary();

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Pointer")
	void ReleaseCursorSecondary();

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Targeting")
	AActor* GetCurrentTarget() const { return CurrentTarget.Get(); }

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Targeting")
	AActor* GetFocusedTarget() const { return FocusedTarget.Get(); }

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Presentation")
	AActor* GetPromptTarget() const { return PromptTarget.Get(); }

	UFUNCTION(BlueprintPure, Category="GKit|Interaction")
	bool GetCurrentAction(EGKitInteractionSlot Slot, FGKitInteractionAction& OutAction) const;

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Presentation")
	FGKitInteractionPresentationData GetPresentationData() const;

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Proximity")
	FVector GetInteractionOriginLocation() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FTimerHandle RefreshTimer;
	TWeakObjectPtr<APlayerController> PointerController;
	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TWeakObjectPtr<UEnhancedInputComponent> BoundInputComponent;
	TWeakObjectPtr<UGKitInputProfile> BoundInputProfile;
	TArray<uint32> InputBindingHandles;
	TWeakObjectPtr<AActor> TargetingCandidate;
	TWeakObjectPtr<AActor> CurrentTarget;
	TWeakObjectPtr<AActor> FocusedTarget;
	TWeakObjectPtr<AActor> PromptTarget;
	TArray<FGKitInteractionAction> CurrentActions;
	FText LastPrimaryLabel;
	FText LastSecondaryLabel;
	FText LastFocusName;
	FGKitInteractionPresentationData LastPresentationData;
	bool bLastRemoteAvailable = false;
	bool bHasLastPresentationData = false;
	bool bWorldInteractionAvailable = true;
	bool bHasExplicitPointerController = false;
	bool bIsRefreshing = false;
	uint8 ActiveInputMask = 0;
	TWeakObjectPtr<AActor> ActiveInputTargets[4];

	void SyncRuntimeSources();
	void SyncInputBindings();
	void RemoveInputBindings();
	void SetWorldInteractionAvailable(bool bAvailable);
	UFUNCTION()
	void HandleWorldInteractionAvailabilityChanged(bool bAvailable);
	void ClearInteractionState();
	void CancelActiveInputs();
	void EndInputLane(EGKitInteractionSlot Slot, EGKitInteractionInputSource Source, bool bCancelled);
	bool PressInputLane(EGKitInteractionSlot Slot, EGKitInteractionInputSource Source);
	void HandlePrimaryStarted();
	void HandlePrimaryEnded();
	void HandleSecondaryStarted();
	void HandleSecondaryEnded();
	void HandleCursorPrimaryStarted();
	void HandleCursorPrimaryEnded();
	void HandleCursorSecondaryStarted();
	void HandleCursorSecondaryEnded();
	int32 GetInputLaneIndex(EGKitInteractionSlot Slot, EGKitInteractionInputSource Source) const;
	void UpdatePointerTargetingCandidate();
	AActor* ResolvePointerActor() const;
	AActor* ResolveProximityActor() const;
	bool IsCandidateUsable(AActor* Candidate) const;
	bool HasFocusFeature(AActor* Candidate) const;
	bool GetRemoteActions(AActor* Candidate, TArray<FGKitInteractionAction>& OutActions) const;
	bool HasAvailableRemoteAction(AActor* Candidate) const;
	bool IsRemoteSlotAvailable(AActor* Candidate, EGKitInteractionSlot Slot, FGKitInteractionAction* OutAction = nullptr) const;
	bool ExecuteCursorSlot(EGKitInteractionSlot Slot);
	bool ExecuteOrdinarySlotOnTarget(AActor* Target, EGKitInteractionSlot Slot);
	bool ExecuteRemoteSlotOnTarget(AActor* Target, EGKitInteractionSlot Slot);
	void NotifyProviderFocus(AActor* Candidate, bool bFocused) const;
	bool GetProfile(AActor* Candidate, FGKitInteractionProfile& OutProfile) const;
	void SetFocusedTarget(AActor* NewTarget);
	void SetCurrentTarget(AActor* NewTarget);
	void BroadcastPresentationIfChanged();
	static UObject* ResolveInteractableProvider(AActor* Candidate);
	static bool FindAction(const TArray<FGKitInteractionAction>& Actions, EGKitInteractionSlot Slot, FGKitInteractionAction& OutAction);
};
