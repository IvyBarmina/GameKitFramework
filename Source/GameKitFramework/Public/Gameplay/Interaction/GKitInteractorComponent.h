#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "Gameplay/Interaction/GKitInteractorProfile.h"
#include "GKitInteractorComponent.generated.h"

class APlayerController;
class UEnhancedInputComponent;
class UGKitInputProfile;
class UGKitInputRouterComponent;
class USceneComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGKitInteractionTargetChangedSignature, AActor*, Target, FText, PrimaryLabel, FText, SecondaryLabel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionFocusChangedSignature, AActor*, Target, FText, DisplayName, bool, bFocusVisible, bool, bRemoteAvailable);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionExecutedSignature, AActor*, Target, EGKitInteractionSlot, Slot, FGameplayTag, ActionTag, bool, bSucceeded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FGKitInteractionInputReleasedSignature, AActor*, Target, EGKitInteractionSlot, Slot, EGKitInteractionInputSource, InputSource, bool, bCancelled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractionPresentationChangedSignature, FGKitInteractionPresentationData, PresentationData);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractionHintActorSignature, AActor*, Actor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractionHintSetChangedSignature, const TArray<AActor*>&, NearbyCandidates);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitInteractorTraceConfigurationChangedSignature);
DECLARE_DELEGATE_RetVal_TwoParams(bool, FGKitInteractorViewpointProvider, FVector&, FRotator&);

/** Reusable interaction capability for a Pawn, NPC, vehicle, or other composed Actor. */
UCLASS(ClassGroup=(GKit), BlueprintType, meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitInteractorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitInteractorComponent();

	/** Authoring/master gate. UIFlow input availability is applied separately by the GKit Input Router. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit")
	bool bInteractionEnabled = true;

	/** Optional reusable layer profile. Without one, the inline Context is used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit")
	TObjectPtr<UGKitInteractorProfile> InteractorProfile = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit", meta=(ShowOnlyInnerProperties))
	FGKitInteractorContext Context;

	/** Binds this component's direct/cursor Press and Release endpoints from the active GKit Input Profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Input")
	bool bBindProfileInteractionActions = true;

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

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Hint")
	FGKitInteractionHintActorSignature OnHintEntered;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Hint")
	FGKitInteractionHintActorSignature OnHintExited;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Hint")
	FGKitInteractionHintSetChangedSignature OnNearbyHintCandidatesChanged;

	/** Lets optional adapters re-resolve after a profile or runtime trace context changes. */
	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Trace")
	FGKitInteractorTraceConfigurationChangedSignature OnTraceConfigurationChanged;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Profile")
	void SetInteractorProfile(UGKitInteractorProfile* NewProfile);

	/** Applies a runtime copy without modifying the selected Data Asset or inline defaults. */
	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Profile")
	void ApplyInteractorContext(const FGKitInteractorContext& NewContext);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Trace")
	void SetTraceEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Trace")
	void SetTraceSource(EGKitInteractionTraceSource Source, USceneComponent* SourceComponent);

	/** Current runtime trace mode after profile resolution. */
	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Trace")
	EGKitInteractionTraceSource GetTraceSource() const { return ActiveContext.Trace.Source; }
	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Trace")
	USceneComponent* GetTraceSourceComponent() const;
	void SetTraceSourceComponentOverride(USceneComponent* SourceComponent);
	/** Legacy adapter overload. The owner token prevents another system from clearing or replacing this override. */
	void SetTraceSourceComponentOverride(USceneComponent* SourceComponent, UObject* OwnerToken);
	void ClearTraceSourceComponentOverride();
	void ClearTraceSourceComponentOverride(UObject* OwnerToken);

	/** Legacy adapter seam for SceneComponent traces. Explicit PlayerView always uses its owning local PlayerController. */
	void SetViewpointProvider(FGKitInteractorViewpointProvider Provider)
	{
		TraceViewpointProvider = MoveTemp(Provider);
		TraceViewpointProviderOwner.Reset();
	}
	/** Owner-scoped legacy adapter overload used by TraceSync compatibility. */
	void SetViewpointProvider(FGKitInteractorViewpointProvider Provider, UObject* OwnerToken);
	void ClearViewpointProvider()
	{
		TraceViewpointProvider.Unbind();
		TraceViewpointProviderOwner.Reset();
	}
	void ClearViewpointProvider(UObject* OwnerToken);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Proximity Direct")
	void SetProximityDirectEnabled(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Proximity Hint")
	void SetProximityHintEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Hint")
	TArray<AActor*> GetNearbyHintCandidates() const;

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
	TWeakObjectPtr<USceneComponent> TraceSourceComponentOverride;
	TWeakObjectPtr<UObject> TraceSourceComponentOverrideOwner;
	FGKitInteractorViewpointProvider TraceViewpointProvider;
	TWeakObjectPtr<UObject> TraceViewpointProviderOwner;
	TWeakObjectPtr<UGKitInputRouterComponent> InputRouter;
	TWeakObjectPtr<UEnhancedInputComponent> BoundInputComponent;
	TWeakObjectPtr<UGKitInputProfile> BoundInputProfile;
	TArray<uint32> InputBindingHandles;
	TWeakObjectPtr<AActor> TargetingCandidate;
	TWeakObjectPtr<AActor> TraceCandidate;
	TWeakObjectPtr<AActor> ExternalTargetingCandidate;
	TWeakObjectPtr<AActor> CurrentTarget;
	TWeakObjectPtr<AActor> FocusedTarget;
	TWeakObjectPtr<AActor> PromptTarget;
	TArray<FGKitInteractionAction> CurrentActions;
	TSet<TWeakObjectPtr<AActor>> NearbyHintCandidates;
	TSet<TWeakObjectPtr<AActor>> HintPresentationCandidates;
	FGKitInteractorContext ActiveContext;
	FText LastPrimaryLabel;
	FText LastSecondaryLabel;
	FText LastFocusName;
	FGKitInteractionPresentationData LastPresentationData;
	bool bLastRemoteAvailable = false;
	bool bHasLastPresentationData = false;
	bool bWorldInteractionAvailable = true;
	bool bHasExplicitPointerController = false;
	bool bAwaitingPossessionAfterUnpossess = false;
	bool bIsRefreshing = false;
	bool bLogNextInteractionInput = false;
	uint8 ActiveInputMask = 0;
	TWeakObjectPtr<AActor> ActiveInputTargets[4];

	void SyncRuntimeSources();
	void SyncInputBindings(bool bForceRebind = false);
	void RemoveInputBindings();
	UFUNCTION() void HandlePawnRestarted(APawn* Pawn);
	void LogInteractionInputOnce(const TCHAR* InputName);
	void SetWorldInteractionAvailable(bool bAvailable);
	UFUNCTION()
	void HandleWorldInteractionAvailabilityChanged(bool bAvailable);
	void ClearResolvedInteractionState();
	void ClearInteractionState();
	void UpdateHintPresentation();
	void SetHintPresentationActive(AActor* Candidate, bool bActive);
	void ClearHintCandidates();
	void UpdateHintCandidates();
	void UpdateRefreshTimer();
	UFUNCTION()
	void HandleHintActorDestroyed(AActor* DestroyedActor);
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
	void UpdateTraceTargetingCandidate();
	bool IsTraceSourceAvailable() const;
	AActor* ResolveTraceActor() const;
	AActor* ResolveCursorActor() const;
	AActor* ResolvePlayerViewActor() const;
	AActor* ResolveComponentTraceActor() const;
	AActor* ResolveWorldTraceActor(const FVector& Start, const FVector& Direction,
		USceneComponent* SourceComponent, AActor* AdditionalIgnoredActor = nullptr) const;
	void DrawDebugTrace(const FVector& Start, const FVector& End, const FHitResult* Hit) const;
	bool GetPlayerViewpoint(FVector& OutLocation, FRotator& OutRotation,
		APlayerController*& OutController) const;
	AActor* ResolveProximityActor() const;
	bool HasAvailableDirectAction(AActor* Candidate, bool bIgnoreRange = false) const;
	bool IsInDirectReach(AActor* Candidate, bool bIgnoreRange = false) const;
	bool ShouldUseRemote(AActor* Candidate) const;
	bool HasFocusFeature(AActor* Candidate) const;
	bool HasHintFeature(AActor* Candidate) const;
	bool GetRemoteActions(AActor* Candidate, TArray<FGKitInteractionAction>& OutActions) const;
	bool HasAvailableRemoteAction(AActor* Candidate) const;
	bool IsRemoteSlotAvailable(AActor* Candidate, EGKitInteractionSlot Slot, FGKitInteractionAction* OutAction = nullptr) const;
	bool ExecuteCursorSlot(EGKitInteractionSlot Slot);
	bool ExecuteTargetSlot(AActor* Target, EGKitInteractionSlot Slot, bool bTraceSource);
	bool ExecuteOrdinarySlotOnTarget(AActor* Target, EGKitInteractionSlot Slot, bool bIgnoreRange = false);
	bool ExecuteRemoteSlotOnTarget(AActor* Target, EGKitInteractionSlot Slot);
	void NotifyProviderFocus(AActor* Candidate, bool bFocused) const;
	void NotifyProviderHint(AActor* Candidate, bool bHinted) const;
	bool GetProfile(AActor* Candidate, FGKitInteractionProfile& OutProfile) const;
	FVector GetTargetInteractionLocation(AActor* Candidate) const;
	void SetFocusedTarget(AActor* NewTarget);
	void SetCurrentTarget(AActor* NewTarget);
	void BroadcastPresentationIfChanged();
	static UObject* ResolveInteractableProvider(AActor* Candidate);
	static bool FindAction(const TArray<FGKitInteractionAction>& Actions, EGKitInteractionSlot Slot, FGKitInteractionAction& OutAction);
};
