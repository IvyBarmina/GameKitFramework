#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "GKitApplicationSubsystem.generated.h"

class UGKitApplicationConfig;
class UGKitTransitionOverlayWidget;
class UGKitLoadingPresentationWidget;
class UGKitWindowWidget;
class UGKitUIFlowSubsystem;
class APlayerController;
class UPackage;

UENUM(BlueprintType)
enum class EGKitApplicationPhase : uint8 { Boot, Frontend, Loading, Gameplay, Paused };
UENUM(BlueprintType)
enum class EGKitWorldRole : uint8 { Frontend, Gameplay, Loading };
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitApplicationPhaseChanged, EGKitApplicationPhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitApplicationPauseChanged, bool, bPaused);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitApplicationError, FText, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitWorldReadinessRequested, UWorld*, World);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitContinueGameRequested);

/** Explicitly activated application lifecycle. Creation of this subsystem never takes over a game session. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitApplicationSubsystem : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 UFUNCTION(BlueprintPure, Category="GKit|Application", meta=(WorldContext="WorldContextObject"))
 static UGKitApplicationSubsystem* GetApplication(UObject* WorldContextObject);
 virtual void Deinitialize() override;
 UFUNCTION(BlueprintCallable, Category="GKit|Application") bool StartNewGame();
 UFUNCTION(BlueprintCallable, Category="GKit|Application") bool TravelToMap(TSoftObjectPtr<UWorld> Map);
 UFUNCTION(BlueprintCallable, Category="GKit|Application") bool ReturnToFrontend();
 UFUNCTION(BlueprintCallable, Category="GKit|Application") bool PauseGame();
 UFUNCTION(BlueprintCallable, Category="GKit|Application") bool ResumeGame();
 UFUNCTION(BlueprintCallable, Category="GKit|Application|Loading") bool ContinueAfterLoad();
 /** Save-system seam: a listener can restore its payload and call TravelToMap with the saved map. */
 UFUNCTION(BlueprintCallable, Category="GKit|Application") void RequestContinueGame() { OnContinueGameRequested.Broadcast(); }
 UFUNCTION(BlueprintPure, Category="GKit|Application") EGKitApplicationPhase GetApplicationPhase() const { return Phase; }
 UFUNCTION(BlueprintPure, Category="GKit|Application") UGKitApplicationConfig* GetApplicationConfig() const { return Config; }
 UFUNCTION(BlueprintPure, Category="GKit|Application") bool IsLifecycleActive() const { return bActive; }
 UFUNCTION(BlueprintPure, Category="GKit|Application") FText GetApplicationError() const { return LastError; }
 UFUNCTION(BlueprintPure, Category="GKit|Application") FName GetCurrentDestination() const { return Destination; }
 UFUNCTION(BlueprintPure, Category="GKit|Application") EGKitWorldRole GetCurrentWorldRole() const { return TargetRole; }
 /** Call from an ordinary GameMode/Blueprint to opt this world into GKit lifecycle. */
 UFUNCTION(BlueprintCallable, Category="GKit|Application", meta=(WorldContext="WorldContextObject"))
 bool RegisterWorldRole(UObject* WorldContextObject, EGKitWorldRole Role);
 /** Game readiness adapters add named blockers during OnWorldReadinessRequested and remove them when ready. */
 UFUNCTION(BlueprintCallable, Category="GKit|Application|Readiness") void SetReadinessBlocker(UWorld* World, FName Name, bool bBlocked);
 UPROPERTY(BlueprintAssignable, Category="GKit|Application") FGKitApplicationPhaseChanged OnApplicationPhaseChanged;
 /** Adapter seam for game clocks; GKit never loads or discovers a game-specific time subsystem. */
 UPROPERTY(BlueprintAssignable, Category="GKit|Application") FGKitApplicationPauseChanged OnPauseChanged;
 UPROPERTY(BlueprintAssignable, Category="GKit|Application") FGKitApplicationError OnApplicationError;
 UPROPERTY(BlueprintAssignable, Category="GKit|Application") FGKitWorldReadinessRequested OnWorldReadinessRequested;
 UPROPERTY(BlueprintAssignable, Category="GKit|Application") FGKitContinueGameRequested OnContinueGameRequested;
private:
 enum class EStep : uint8 { Idle, FadeToLoading, WaitingLoadingWorld, LoadingWorldReady, Preloading, Departing, FadeToDestination, WaitingDestination, Revealing };
 UPROPERTY(Transient) TObjectPtr<UGKitApplicationConfig> Config;
 UPROPERTY(Transient) TObjectPtr<UGKitTransitionOverlayWidget> Overlay;
 UPROPERTY(Transient) TObjectPtr<UGKitLoadingPresentationWidget> LoadingPresentation;
 UPROPERTY(Transient) TObjectPtr<UPackage> DestinationPackage;
 UPROPERTY(Transient) TObjectPtr<UWorld> DestinationWorld;
 TWeakObjectPtr<UWorld> ReadyWorld;
 TWeakObjectPtr<UGKitWindowWidget> PauseWindow;
 TWeakObjectPtr<APlayerController> PauseController;
 TSet<FName> ReadinessBlockers;
 FDelegateHandle PostLoadHandle, TravelFailureHandle, PauseDeactivatedHandle;
 FTSTicker::FDelegateHandle Ticker;
 EGKitApplicationPhase Phase = EGKitApplicationPhase::Boot;
 EGKitApplicationPhase PreviousPhase = EGKitApplicationPhase::Gameplay;
 EGKitWorldRole TargetRole = EGKitWorldRole::Gameplay;
 EStep Step = EStep::Idle;
 FName Destination, IntermediateMap;
 FText LastError;
 double Deadline = 0;
 uint32 Generation = 0;
 bool bActive = false, bTransition = false, bLoadingReady = false, bPackageReady = false;
 bool bOwnsPause = false, bResuming = false;
 bool Activate();
 bool BeginTravel(TSoftObjectPtr<UWorld> Map, EGKitWorldRole Role);
 bool Tick(float Delta);
 void PostLoadMap(UWorld* World);
 void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
 bool EnsureOverlay();
 bool EnsureLoading();
 bool EnsureRoot(UWorld* World, EGKitWorldRole Role);
 void BeginReadiness(UWorld* World);
 void StartPreload();
 void OpenDestination();
 void ClearLoading();
 void Fail(const FText& Error);
 void SetPhase(EGKitApplicationPhase Value);
 bool ReleasePause();
 void PauseDeactivated();
 APlayerController* LocalController() const;
 UGKitUIFlowSubsystem* Flow() const;
 UFUNCTION() void FadeFinished(bool bToColor, bool bSucceeded);
 UFUNCTION() void LoadingReady();
 UFUNCTION() void ManualContinue();
 UFUNCTION() void DepartureFinished();
};
