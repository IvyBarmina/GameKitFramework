#include "Presentation/UI/GKitUIRootHostComponent.h"

#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Presentation/UI/GKitUIRootWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitUIRootHost, Log, All);

UGKitUIRootHostComponent::UGKitUIRootHostComponent() { PrimaryComponentTick.bCanEverTick = false; }

bool UGKitUIRootHostComponent::SetUIRootOverride(TSubclassOf<UGKitUIRootWidget> RootClass)
{
	if (!RootClass) return false;
	UIRootClassOverride = RootClass;
	return true;
}

void UGKitUIRootHostComponent::ClearUIRootOverride() { UIRootClassOverride = nullptr; }

bool UGKitUIRootHostComponent::EnsureUIRoot(const EGKitUIRootMode Mode)
{
	TSubclassOf<UGKitUIRootWidget> ResolvedClass;
	if (!ResolveRootClass(Mode, ResolvedClass)) return false;
	if (IsValid(ActiveUIRoot) && ActiveMode == Mode && ActiveUIRoot->GetClass() == ResolvedClass.Get()) return true;
	return ReplaceUIRoot(Mode);
}

bool UGKitUIRootHostComponent::ReplaceUIRoot(const EGKitUIRootMode Mode)
{
	APlayerController* PlayerController = GetLocalPlayerController();
	TSubclassOf<UGKitUIRootWidget> ResolvedClass;
	if (!PlayerController || !ResolveRootClass(Mode, ResolvedClass))
	{
		return false;
	}

	ReleaseActiveUIRoot();
	UGKitUIRootWidget* NewRoot = CreateWidget<UGKitUIRootWidget>(PlayerController, ResolvedClass);
	if (!NewRoot)
	{
		UE_LOG(LogGKitUIRootHost, Error, TEXT("Failed to create UI Root class '%s'."), *GetNameSafe(ResolvedClass.Get()));
		return false;
	}
	if (!NewRoot->AddToPlayerScreen())
	{
		NewRoot->RemoveFromParent();
		UE_LOG(LogGKitUIRootHost, Error, TEXT("Failed to add UI Root '%s' to the local player's screen."), *GetNameSafe(NewRoot));
		return false;
	}
	ActiveUIRoot = NewRoot;
	ActiveMode = Mode;
	return true;
}

APlayerController* UGKitUIRootHostComponent::GetLocalPlayerController() const
{
	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	return PlayerController && PlayerController->IsLocalController() && PlayerController->GetLocalPlayer() ? PlayerController : nullptr;
}

bool UGKitUIRootHostComponent::ResolveRootClass(const EGKitUIRootMode Mode, TSubclassOf<UGKitUIRootWidget>& OutClass) const
{
	OutClass = nullptr;
	if (UIRootClassOverride)
	{
		OutClass = UIRootClassOverride;
		return true;
	}
	UGKitApplicationConfig* Config = UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig();
	if (!IsValid(Config))
	{
		UE_LOG(LogGKitUIRootHost, Error, TEXT("Cannot resolve UI Root: Default Application Config is unavailable."));
		return false;
	}
	const TSoftClassPtr<UUserWidget>& RootSoftClass = Mode == EGKitUIRootMode::Frontend ? Config->FrontendUIRootClass : Config->GameUIRootClass;
	if (RootSoftClass.IsNull())
	{
		UE_LOG(LogGKitUIRootHost, Error, TEXT("Cannot resolve %s UI Root: the matching Root Class is not configured."), Mode == EGKitUIRootMode::Frontend ? TEXT("Frontend") : TEXT("Game"));
		return false;
	}
	UClass* LoadedClass = RootSoftClass.LoadSynchronous();
	if (!LoadedClass || !LoadedClass->IsChildOf(UGKitUIRootWidget::StaticClass()))
	{
		UE_LOG(LogGKitUIRootHost, Error, TEXT("Configured %s UI Root class is missing or does not inherit UGKitUIRootWidget."), Mode == EGKitUIRootMode::Frontend ? TEXT("Frontend") : TEXT("Game"));
		return false;
	}
	OutClass = LoadedClass;
	return true;
}

void UGKitUIRootHostComponent::ReleaseActiveUIRoot()
{
	UGKitUIRootWidget* ReleasedRoot = ActiveUIRoot;
	ActiveUIRoot = nullptr;
	if (IsValid(ReleasedRoot))
	{
		ReleasedRoot->RemoveFromParent();
	}
}

void UGKitUIRootHostComponent::ReleaseUIRoot()
{
	ReleaseActiveUIRoot();
}

void UGKitUIRootHostComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseActiveUIRoot();
	Super::EndPlay(EndPlayReason);
}

void UGKitUIRootHostComponent::OnComponentDestroyed(const bool bDestroyingHierarchy)
{
	ReleaseActiveUIRoot();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
