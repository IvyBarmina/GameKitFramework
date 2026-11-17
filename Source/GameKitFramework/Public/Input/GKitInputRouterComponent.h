#pragma once

#include "CoreMinimal.h"
#include "Application/Composition/GKitApplicationSubsystem.h"
#include "Components/ActorComponent.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "GKitInputRouterComponent.generated.h"

class UEnhancedInputLocalPlayerSubsystem;
class UEnhancedInputComponent;
class UInputAction;
class UInputComponent;
class UGKitInputProfile;
class UGKitUIFlowSubsystem;
class UInputMappingContext;
class ULocalPlayer;
class APlayerController;
class APawn;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInputAvailabilityChangedSignature, bool, bAvailable);

/** Applies the active GKit profile and the existing Application/UIFlow policies to one local player. */
UCLASS(BlueprintType, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitInputRouterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitInputRouterComponent();

	/** Re-evaluates Application Phase, UI Flow policy, profile and explicitly requested input modes. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input")
	void RefreshInputRouting();

	/** Enables the profile's Inspect context and suppresses Gameplay context while Inspect is active. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Modes")
	void SetInspectInputEnabled(bool bEnabled);

	/** Adds the optional Cinematic context. Gameplay mappings are blocked by default while it is active. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Modes")
	void SetCinematicInputEnabled(bool bEnabled, bool bBlockGameplayInput = true);

	/** Owner-scoped temporary camera policy. Releasing one owner never clears another system's block. */
	void SetCameraInputBlocked(FGuid PolicyOwner, bool bBlocked);
	void ClearCameraInputPolicy(FGuid PolicyOwner);

	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsGameplayInputAvailable() const { return bGameplayInputAvailable; }

	/** False asks gameplay interaction components to cancel and release active Press/Hold actions. */
	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsWorldInteractionAvailable() const { return bWorldInteractionAvailable; }

	/** Camera input can remain available in Loading while gameplay movement is disabled. */
	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsCameraInputAvailable() const { return bCameraInputAvailable; }

	UFUNCTION(BlueprintPure, Category="GKit|Input")
	UGKitInputProfile* GetActiveInputProfile() const { return ActiveInputProfile; }

	UPROPERTY(BlueprintAssignable, Category="GKit|Input")
	FGKitInputAvailabilityChangedSignature OnGameplayInputAvailabilityChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Input")
	FGKitInputAvailabilityChangedSignature OnWorldInteractionAvailabilityChanged;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UGKitInputProfile> ActiveInputProfile = nullptr;

	/** Strong references keep only the contexts applied by this component alive until they are removed. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputMappingContext>> ManagedMappingContexts;

	TMap<UInputMappingContext*, int32> ManagedContextPriorities;
	FSoftObjectPath ResolvedProfilePath;
	TWeakObjectPtr<ULocalPlayer> CachedLocalPlayer;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> CachedInputSubsystem;
	TWeakObjectPtr<UEnhancedInputComponent> LoadingConfirmInputComponent;
	TWeakObjectPtr<UInputAction> LoadingConfirmAction;
	TWeakObjectPtr<UInputComponent> CachedInputComponent;
	TWeakObjectPtr<UEnhancedInputComponent> GameplayBackInputComponent;
	TWeakObjectPtr<UInputAction> GameplayBackAction;
	TWeakObjectPtr<UGKitApplicationSubsystem> ApplicationSubsystem;
	TWeakObjectPtr<UGKitUIFlowSubsystem> UIFlowSubsystem;
	uint32 LoadingConfirmBindingHandle = 0;
	uint32 GameplayBackBindingHandle = 0;
	bool bHasLoadingConfirmBinding = false;
	bool bHasGameplayBackBinding = false;

	bool bInspectInputEnabled = false;
	bool bCinematicInputEnabled = false;
	bool bCinematicBlocksGameplayInput = true;
	TSet<FGuid> CameraInputBlockOwners;
	bool bGameplayInputAvailable = false;
	bool bCameraInputAvailable = false;
	bool bWorldInteractionAvailable = false;
	bool bHasPublishedAvailability = false;
	bool bCapturedControllerInputState = false;
	bool bPreviousShowMouseCursor = false;
	bool bPreviousEnableClickEvents = false;
	bool bPreviousEnableMouseOverEvents = false;

	APlayerController* GetLocalPlayerController() const;
	void BindApplicationSubsystem();
	void BindLocalPlayerSubsystems();
	UGKitInputProfile* ResolveInputProfile();
	void RefreshLoadingConfirmBinding(EGKitApplicationPhase Phase);
	void RemoveLoadingConfirmBinding();
	void RefreshGameplayBackBinding(EGKitApplicationPhase Phase);
	void RemoveGameplayBackBinding();
	void ReconcileMappingContexts(EGKitApplicationPhase Phase, const FGKitUIFlowPolicy& Policy, bool bHasActiveFlowEntry);
	void RemoveManagedMappingContexts();
	void SetAvailability(bool bGameplayAvailable, bool bInteractionAvailable);
	void ApplyCursorVisibility(EGKitApplicationPhase Phase, const FGKitUIFlowPolicy& Policy, bool bHasActiveFlowEntry);
	void RestoreControllerInputState();

	UFUNCTION()
	void HandleApplicationPhaseChanged(EGKitApplicationPhase Phase);

	UFUNCTION()
	void HandleEffectivePolicyChanged(FGKitUIFlowPolicy Policy, bool bHasActiveFlowEntry);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleLoadingConfirmAction(const FInputActionValue& Value);
	void HandleGameplayBackAction(const FInputActionValue& Value);
};
