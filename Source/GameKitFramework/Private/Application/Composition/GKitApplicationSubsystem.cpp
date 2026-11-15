#include "Application/Composition/GKitApplicationSubsystem.h"
#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "Application/Presentation/GKitTransitionOverlayWidget.h"
#include "Application/Presentation/GKitLoadingPresentationWidget.h"
#include "Presentation/UI/GKitUIRootHostComponent.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NativeGameplayTags.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitApplication, Log, All);

// Register built-in routes when the module loads, before authored Screen Registry assets deserialize.
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UI_Window_Frontend, "UI.Window.Frontend");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UI_Window_Pause, "UI.Window.Pause");

UGKitApplicationSubsystem* UGKitApplicationSubsystem::GetApplication(UObject* Context)
{
 UWorld* World = Context ? Context->GetWorld() : nullptr;
 UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
 return Instance ? Instance->GetSubsystem<UGKitApplicationSubsystem>() : nullptr;
}

bool UGKitApplicationSubsystem::Activate()
{
 if (bActive) return true;
 Config = UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig();
 if (!Config) { Fail(NSLOCTEXT("GKit", "MissingConfig", "Application Config is unavailable.")); return false; }
 bActive = true;
 PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::PostLoadMap);
 if (GEngine) TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::TravelFailure);
 Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Tick));
 return true;
}

APlayerController* UGKitApplicationSubsystem::LocalController() const
{
 ULocalPlayer* Player = GetGameInstance()->GetFirstGamePlayer();
 return Player ? Player->GetPlayerController(GetWorld()) : nullptr;
}
UGKitUIFlowSubsystem* UGKitApplicationSubsystem::Flow() const
{
 APlayerController* PC = LocalController();
 return PC && PC->GetLocalPlayer() ? PC->GetLocalPlayer()->GetSubsystem<UGKitUIFlowSubsystem>() : nullptr;
}
void UGKitApplicationSubsystem::SetPhase(EGKitApplicationPhase Value)
{
 if (Phase == Value) return;
 Phase = Value;
 OnApplicationPhaseChanged.Broadcast(Phase);
}
bool UGKitApplicationSubsystem::StartNewGame()
{
 return Activate() && BeginTravel(Config->DefaultGameMap, EGKitWorldRole::Gameplay);
}
bool UGKitApplicationSubsystem::TravelToMap(TSoftObjectPtr<UWorld> Map)
{
 return Activate() && BeginTravel(Map, EGKitWorldRole::Gameplay);
}
bool UGKitApplicationSubsystem::ReturnToFrontend()
{
 return Activate() && BeginTravel(Config->FrontendMap, EGKitWorldRole::Frontend);
}
bool UGKitApplicationSubsystem::BeginTravel(TSoftObjectPtr<UWorld> Map, EGKitWorldRole Role)
{
 if (bTransition) return false;
 const FString Package = Map.ToSoftObjectPath().GetLongPackageName();
 if (Map.IsNull() || !FPackageName::IsValidLongPackageName(Package) || !FPackageName::DoesPackageExist(Package))
 { Fail(NSLOCTEXT("GKit", "InvalidMap", "Destination map is missing or invalid.")); return false; }
 const FString Loading = Config->LoadingMap.ToSoftObjectPath().GetLongPackageName();
 if (!Config->LoadingMap.IsNull() && (!FPackageName::IsValidLongPackageName(Loading) || !FPackageName::DoesPackageExist(Loading)))
 { Fail(NSLOCTEXT("GKit", "InvalidLoadingMap", "Loading map is missing or invalid.")); return false; }
 if (!EnsureOverlay()) { Fail(NSLOCTEXT("GKit", "MissingOverlay", "Transition Overlay could not be created.")); return false; }
 if (!ReleasePause()) return false;
 ++Generation;
 Destination = FName(*Package);
 IntermediateMap = Loading == Package ? NAME_None : FName(*Loading);
 TargetRole = Role;
 bTransition = true;
 bPackageReady = false;
 bLoadingReady = false;
 LastError = FText::GetEmpty();
 DestinationPackage = nullptr;
 DestinationWorld = nullptr;
 ReadinessBlockers.Reset();
 Step = EStep::FadeToLoading;
 Deadline = FPlatformTime::Seconds() + 30.0;
 SetPhase(EGKitApplicationPhase::Loading);
 if (UGKitUIFlowSubsystem* UI = Flow())
 {
  UI->SetGameplayInputAvailable(false, true);
  UI->SetPresentationInputSuppressed(true);
 }
 Overlay->FadeToColor(FLinearColor::Black, 0.35f);
 return bTransition;
}
bool UGKitApplicationSubsystem::EnsureOverlay()
{
 if (Overlay)
 {
  Overlay->OnTransitionFinished.AddUniqueDynamic(this, &ThisClass::FadeFinished);
  return true;
 }
 UClass* Class = Config->TransitionOverlayClass.LoadSynchronous();
 if (!Class || !Class->IsChildOf(UGKitTransitionOverlayWidget::StaticClass())) return false;
 Overlay = CreateWidget<UGKitTransitionOverlayWidget>(GetGameInstance(), Class);
 if (!Overlay) return false;
 FGameViewportWidgetSlot Slot;
 Slot.ZOrder = 10000;
 Slot.bAutoRemoveOnWorldRemoved = false;
 UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get();
 if (!Viewport || !Viewport->AddWidget(Overlay, Slot)) { Overlay = nullptr; return false; }
 Overlay->OnTransitionFinished.AddUniqueDynamic(this, &ThisClass::FadeFinished);
 return true;
}
bool UGKitApplicationSubsystem::EnsureLoading()
{
 if (LoadingPresentation) return true;
 UClass* Class = Config->LoadingPresentationClass.LoadSynchronous();
 if (!Class || !Class->IsChildOf(UGKitLoadingPresentationWidget::StaticClass())) return false;
 LoadingPresentation = CreateWidget<UGKitLoadingPresentationWidget>(GetGameInstance(), Class);
 if (!LoadingPresentation) return false;
 FGameViewportWidgetSlot Slot;
 Slot.ZOrder = 9999;
 Slot.bAutoRemoveOnWorldRemoved = false;
 UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get();
 if (!Viewport || !Viewport->AddWidget(LoadingPresentation, Slot)) { LoadingPresentation = nullptr; return false; }
 LoadingPresentation->OnLoadingPresentationReady.AddUniqueDynamic(this, &ThisClass::LoadingReady);
 LoadingPresentation->OnManualContinueRequested.AddUniqueDynamic(this, &ThisClass::ManualContinue);
 LoadingPresentation->OnDepartureFinished.AddUniqueDynamic(this, &ThisClass::DepartureFinished);
 LoadingPresentation->SetLoadingStatus(NSLOCTEXT("GKit", "Loading", "Loading…"));
 LoadingPresentation->BeginLoadingPresentation();
 return true;
}
void UGKitApplicationSubsystem::FadeFinished(bool bToColor, bool bSucceeded)
{
 if (!bTransition) return;
 if (!bSucceeded) { Fail(NSLOCTEXT("GKit", "FadeFailed", "Transition fade failed or was interrupted.")); return; }
 if (bToColor && (!Overlay || !Overlay->IsFullyOpaque()))
 { Fail(NSLOCTEXT("GKit", "FadeNotOpaque", "Transition surface is not opaque; travel was stopped.")); return; }
 if (bToColor && Step == EStep::FadeToLoading)
 {
  if (!IntermediateMap.IsNone())
  {
   Step = EStep::WaitingLoadingWorld;
   if (APlayerController* PC = LocalController())
    if (UGKitUIRootHostComponent* Host = PC->FindComponentByClass<UGKitUIRootHostComponent>()) Host->ReleaseUIRoot();
   UGameplayStatics::OpenLevel(GetGameInstance(), IntermediateMap);
  }
  else
  {
   if (!EnsureLoading()) { Fail(NSLOCTEXT("GKit", "LoadingMissing", "Loading Presentation is unavailable.")); return; }
   Step = EStep::LoadingWorldReady;
  }
 }
 else if (!bToColor && Step == EStep::Preloading) StartPreload();
 else if (bToColor && Step == EStep::FadeToDestination) OpenDestination();
 else if (!bToColor && Step == EStep::Revealing)
 {
  bTransition = false;
  Step = EStep::Idle;
  Deadline = 0;
  DestinationPackage = nullptr;
  DestinationWorld = nullptr;
  SetPhase(TargetRole == EGKitWorldRole::Frontend ? EGKitApplicationPhase::Frontend : EGKitApplicationPhase::Gameplay);
  if (UGKitUIFlowSubsystem* UI = Flow())
  {
   UI->SetPresentationInputSuppressed(false);
   UI->SetGameplayInputAvailable(TargetRole == EGKitWorldRole::Gameplay);
  }
 }
}
void UGKitApplicationSubsystem::PostLoadMap(UWorld* World)
{
 if (!bTransition || !World || World->GetGameInstance() != GetGameInstance()) return;
 FString Package = World->GetOutermost()->GetName();
 if (!World->StreamingLevelsPrefix.IsEmpty()) Package.ReplaceInline(*World->StreamingLevelsPrefix, TEXT(""));
 if (Step == EStep::WaitingLoadingWorld && FName(*Package) == IntermediateMap)
 {
  if (!EnsureLoading()) { Fail(NSLOCTEXT("GKit", "LoadingMissing", "Loading Presentation is unavailable.")); return; }
  Step = EStep::LoadingWorldReady;
 }
 else if (Step == EStep::WaitingDestination && FName(*Package) == Destination) BeginReadiness(World);
}
void UGKitApplicationSubsystem::BeginReadiness(UWorld* World)
{
 ReadyWorld = World;
 ReadinessBlockers.Reset();
 Deadline = FPlatformTime::Seconds() + 30.0;
 OnWorldReadinessRequested.Broadcast(World);
}
bool UGKitApplicationSubsystem::RegisterWorldRole(UObject* Context, EGKitWorldRole Role)
{
 UWorld* World = Context ? Context->GetWorld() : nullptr;
 if (!World || World->GetGameInstance() != GetGameInstance() || !Activate()) return false;
 if (bTransition) return (Role == EGKitWorldRole::Loading && Step == EStep::WaitingLoadingWorld) || Role == TargetRole;
 if (Role == EGKitWorldRole::Loading) return false;
 TargetRole = Role;
 bTransition = true;
 Step = EStep::WaitingDestination;
 BeginReadiness(World);
 SetPhase(EGKitApplicationPhase::Loading);
 return true;
}
void UGKitApplicationSubsystem::SetReadinessBlocker(UWorld* World, FName Name, bool bBlocked)
{
 if (!bTransition || Step != EStep::WaitingDestination || !World || World != ReadyWorld.Get() || Name.IsNone()) return;
 if (bBlocked) ReadinessBlockers.Add(Name); else ReadinessBlockers.Remove(Name);
}
bool UGKitApplicationSubsystem::EnsureRoot(UWorld* World, EGKitWorldRole Role)
{
 APlayerController* PC = LocalController();
 if (!World || !World->HasBegunPlay() || !PC || PC->GetWorld() != World || !PC->IsLocalController()) return false;
 UGKitUIRootHostComponent* Host = PC->FindComponentByClass<UGKitUIRootHostComponent>();
 if (!Host) { Fail(NSLOCTEXT("GKit", "MissingHost", "Local PlayerController requires a GKit UI Root Host Component.")); return false; }
 if (!Host->EnsureUIRoot(Role == EGKitWorldRole::Frontend ? EGKitUIRootMode::Frontend : EGKitUIRootMode::Game))
 { Fail(NSLOCTEXT("GKit", "RootFailed", "UI Root could not be created. Check the configured Root Class and authored stacks.")); return false; }
 UGKitUIFlowSubsystem* UI = Flow();
 return Host->GetActiveUIRoot() && UI && UI->HasRegisteredStacks();
}
bool UGKitApplicationSubsystem::Tick(float)
{
 if (!bTransition) return true;
 if (Deadline > 0 && FPlatformTime::Seconds() > Deadline)
 { Fail(NSLOCTEXT("GKit", "ReadinessTimeout", "Application transition timed out. Check world, local player, UI Root and readiness blockers.")); return true; }
 if (Step == EStep::LoadingWorldReady && bLoadingReady && GetWorld() && GetWorld()->HasBegunPlay() && LocalController())
 {
  Step = EStep::Preloading;
  Overlay->FadeToTransparent(0.35f);
 }
 else if (Step == EStep::Preloading && LoadingPresentation && !bPackageReady)
  LoadingPresentation->SetDestinationPackageProgress(GetAsyncLoadPercentage(Destination));
 else if (Step == EStep::WaitingDestination && ReadyWorld.IsValid() && ReadinessBlockers.IsEmpty() && EnsureRoot(ReadyWorld.Get(), TargetRole))
 {
  if (!bTransition) return true;
  if (TargetRole == EGKitWorldRole::Frontend)
  {
   FGKitWindowRequest Request;
   Request.Route = TAG_UI_Window_Frontend;
   if (!Flow()->OpenWindow(Request)) { Fail(NSLOCTEXT("GKit", "FrontendFailed", "Frontend route could not be opened.")); return true; }
  }
  Step = EStep::Revealing;
  if (Overlay) Overlay->FadeToTransparent(0.35f);
  else
  {
   bTransition = false; Step = EStep::Idle; Deadline = 0;
   SetPhase(TargetRole == EGKitWorldRole::Frontend ? EGKitApplicationPhase::Frontend : EGKitApplicationPhase::Gameplay);
   if (UGKitUIFlowSubsystem* UI = Flow())
   {
    UI->SetPresentationInputSuppressed(false);
    UI->SetGameplayInputAvailable(TargetRole == EGKitWorldRole::Gameplay);
   }
  }
 }
 return true;
}
void UGKitApplicationSubsystem::LoadingReady() { if (bTransition) bLoadingReady = true; }
void UGKitApplicationSubsystem::StartPreload()
{
 Deadline = FPlatformTime::Seconds() + 120.0;
 const uint32 Token = Generation;
 TWeakObjectPtr<UGKitApplicationSubsystem> Weak(this);
 const int32 Id = LoadPackageAsync(Destination.ToString(), FLoadPackageAsyncDelegate::CreateLambda(
  [Weak, Token](const FName& PackageName, UPackage* Package, EAsyncLoadingResult::Type Result)
  {
   UGKitApplicationSubsystem* Self = Weak.Get();
   if (!Self || !Self->bTransition || Self->Generation != Token) return;
   UWorld* MapWorld = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
   if (Result != EAsyncLoadingResult::Succeeded || !MapWorld || PackageName != Self->Destination)
   { Self->Fail(NSLOCTEXT("GKit", "PreloadFailed", "Destination package did not load a valid map World.")); return; }
   Self->DestinationPackage = Package;
   Self->DestinationWorld = MapWorld;
   Self->bPackageReady = true;
   Self->Deadline = 0; // An intentional manual-continue wait has no timeout.
   Self->LoadingPresentation->SetDestinationPackageProgress(-1.0f);
   Self->LoadingPresentation->SetDestinationReady(true);
   Self->LoadingPresentation->SetLoadingStatus(NSLOCTEXT("GKit", "ReadyToContinue", "Ready to continue"));
   if (Self->LoadingPresentation->bAutoContinueWhenReady) Self->ContinueAfterLoad();
  }));
 if (Id == INDEX_NONE) Fail(NSLOCTEXT("GKit", "PreloadRejected", "Destination package could not be queued for loading."));
}
void UGKitApplicationSubsystem::ManualContinue() { ContinueAfterLoad(); }
bool UGKitApplicationSubsystem::ContinueAfterLoad()
{
 if (!bTransition || Step != EStep::Preloading || !bPackageReady || !LoadingPresentation) return false;
 Step = EStep::Departing;
 Deadline = FPlatformTime::Seconds() + 30.0;
 LoadingPresentation->RequestDeparture();
 return true;
}
void UGKitApplicationSubsystem::DepartureFinished()
{
 if (!bTransition || Step != EStep::Departing) return;
 Step = EStep::FadeToDestination;
 Overlay->FadeToColor(FLinearColor::Black, 0.35f);
}
void UGKitApplicationSubsystem::OpenDestination()
{
 if (!bTransition || !DestinationWorld || !DestinationPackage) return;
 ClearLoading();
 if (APlayerController* PC = LocalController())
  if (UGKitUIRootHostComponent* Host = PC->FindComponentByClass<UGKitUIRootHostComponent>()) Host->ReleaseUIRoot();
 ReadyWorld.Reset();
 Step = EStep::WaitingDestination;
 Deadline = FPlatformTime::Seconds() + 30.0;
 UGameplayStatics::OpenLevel(GetGameInstance(), Destination);
}
void UGKitApplicationSubsystem::ClearLoading()
{
 if (!LoadingPresentation) return;
 LoadingPresentation->OnLoadingPresentationReady.RemoveAll(this);
 LoadingPresentation->OnManualContinueRequested.RemoveAll(this);
 LoadingPresentation->OnDepartureFinished.RemoveAll(this);
 LoadingPresentation->RemoveFromParent();
 LoadingPresentation = nullptr;
 bLoadingReady = false;
}
bool UGKitApplicationSubsystem::PauseGame()
{
 if (!bActive || bTransition || bOwnsPause || Phase != EGKitApplicationPhase::Gameplay) return false;
 APlayerController* PC = LocalController();
 UGKitUIFlowSubsystem* UI = Flow();
 if (!PC || !PC->GetWorld() || !UI || !UI->HasRegisteredStacks() || !UI->HasNoActiveEntries()) return false;
 const FGameplayTag Tag = TAG_UI_Window_Pause;
 if (!Tag.IsValid()) return false;
 bOwnsPause = !PC->GetWorld()->IsPaused();
 PauseController = PC;
 if (bOwnsPause && !PC->SetPause(true)) { bOwnsPause = false; PauseController.Reset(); return false; }
 FGKitWindowRequest Request; Request.Route = Tag;
 const uint32 AdmissionGeneration = Generation;
 UGKitWindowWidget* Window = UI->OpenWindow(Request);
 if (Generation != AdmissionGeneration || bTransition || Phase != EGKitApplicationPhase::Gameplay)
 {
  if (Window) Window->DeactivateWidget();
  ReleasePause();
  return false;
 }
 if (!Window || !Window->IsActivated()) { ReleasePause(); return false; }
 PauseWindow = Window;
 PauseDeactivatedHandle = Window->OnDeactivated().AddUObject(this, &ThisClass::PauseDeactivated);
 PreviousPhase = Phase;
 SetPhase(EGKitApplicationPhase::Paused);
 if (Phase == EGKitApplicationPhase::Paused && PauseWindow.Get() == Window) OnPauseChanged.Broadcast(true);
 return true;
}
bool UGKitApplicationSubsystem::ReleasePause()
{
 APlayerController* PC = PauseController.Get();
 if (bOwnsPause && PC && PC->GetWorld() && PC->GetWorld()->IsPaused() && !PC->SetPause(false))
 {
  // A failed opening rollback must remain recoverable through ResumeGame.
  if (Phase == EGKitApplicationPhase::Gameplay)
  {
   PreviousPhase = Phase;
   SetPhase(EGKitApplicationPhase::Paused);
   if (Phase == EGKitApplicationPhase::Paused && bOwnsPause) OnPauseChanged.Broadcast(true);
  }
  LastError = NSLOCTEXT("GKit", "PauseReleaseFailed", "World pause could not be released. Resume can be retried.");
  OnApplicationError.Broadcast(LastError);
  return false;
 }
 bOwnsPause = false;
 PauseController.Reset();
 if (UGKitWindowWidget* Window = PauseWindow.Get()) Window->OnDeactivated().Remove(PauseDeactivatedHandle);
 PauseWindow.Reset();
 PauseDeactivatedHandle.Reset();
 if (Phase == EGKitApplicationPhase::Paused)
 {
  SetPhase(PreviousPhase);
  OnPauseChanged.Broadcast(false);
 }
 return true;
}
bool UGKitApplicationSubsystem::ResumeGame()
{
 if (bResuming || Phase != EGKitApplicationPhase::Paused) return false;
 APlayerController* PC = PauseController.Get();
 if (bOwnsPause && PC && PC->GetWorld()->IsPaused() && !PC->SetPause(false)) return false;
 TGuardValue<bool> Guard(bResuming, true);
 if (UGKitWindowWidget* Window = PauseWindow.Get()) Window->DeactivateWidget();
 return ReleasePause();
}
void UGKitApplicationSubsystem::PauseDeactivated() { if (!bResuming) ReleasePause(); }
void UGKitApplicationSubsystem::TravelFailure(UWorld* World, ETravelFailure::Type, const FString& Error)
{
 if (bTransition && World && World->GetGameInstance() == GetGameInstance()) Fail(FText::FromString(Error));
}
void UGKitApplicationSubsystem::Fail(const FText& Error)
{
 LastError = Error;
 UE_LOG(LogGKitApplication, Error, TEXT("%s"), *Error.ToString());
 if (!bTransition)
 {
  OnApplicationError.Broadcast(Error);
  return;
 }
 ++Generation;
 bTransition = false;
 Step = EStep::Idle;
 Deadline = 0;
 ClearLoading();
 DestinationPackage = nullptr;
 DestinationWorld = nullptr;
 ReadyWorld.Reset();
 ReadinessBlockers.Reset();
 if (UGKitUIFlowSubsystem* UI = Flow()) UI->SetPresentationInputSuppressed(false);
 if (APlayerController* PC = LocalController())
  if (UGKitUIRootHostComponent* Host = PC->FindComponentByClass<UGKitUIRootHostComponent>()) Host->ReleaseUIRoot();
 if (Overlay)
 {
  Overlay->OnTransitionFinished.RemoveAll(this);
  Overlay->FadeToColor(FLinearColor::Black, 0.0f);
 }
 SetPhase(EGKitApplicationPhase::Boot);
 OnApplicationError.Broadcast(Error);
}
void UGKitApplicationSubsystem::Deinitialize()
{
 ++Generation;
 bTransition = false;
 ReleasePause();
 ClearLoading();
 if (bActive)
 {
  if (UGKitUIFlowSubsystem* UI = Flow())
  {
   UI->SetPresentationInputSuppressed(false);
   UI->SetGameplayInputAvailable(true);
  }
 }
 if (Overlay) { Overlay->OnTransitionFinished.RemoveAll(this); Overlay->RemoveFromParent(); Overlay = nullptr; }
 FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
 if (GEngine) GEngine->OnTravelFailure().Remove(TravelFailureHandle);
 if (Ticker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
 Ticker.Reset();
 DestinationWorld = nullptr;
 DestinationPackage = nullptr;
 Config = nullptr;
 bActive = false;
 Super::Deinitialize();
}
