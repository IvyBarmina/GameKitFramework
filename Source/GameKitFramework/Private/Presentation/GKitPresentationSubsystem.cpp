#include "Presentation/GKitPresentationSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/ActorComponent.h"
#include "Presentation/UI/GKitUIFlowSubsystem.h"
#include "Presentation/UI/GKitUIRootWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitPresentation, Log, All);

bool UGKitPresentationSubsystem::ResolveLocalPlayer(
	UObject* RequestContext,
	APlayerController* ExplicitPlayerController,
	ULocalPlayer*& OutLocalPlayer) const
{
	OutLocalPlayer = nullptr;
	if (ExplicitPlayerController && !IsValid(ExplicitPlayerController))
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its explicit PlayerController is no longer valid."));
		return false;
	}
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: Game Instance is unavailable."));
		return false;
	}
	if (ExplicitPlayerController)
	{
		if (!ExplicitPlayerController->IsLocalController() || ExplicitPlayerController->GetGameInstance() != GameInstance)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: the explicit PlayerController is not a local controller in this Game Instance."));
			return false;
		}
		OutLocalPlayer = ExplicitPlayerController->GetLocalPlayer();
		if (!OutLocalPlayer)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: the explicit local PlayerController has no LocalPlayer."));
			return false;
		}
		return true;
	}
	if (RequestContext && !IsValid(RequestContext))
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its context object is no longer valid."));
		return false;
	}
	if (ULocalPlayer* ContextPlayer = Cast<ULocalPlayer>(RequestContext))
	{
		if (ContextPlayer->GetGameInstance() != GameInstance)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its LocalPlayer belongs to a different Game Instance."));
			return false;
		}
		OutLocalPlayer = ContextPlayer;
		return true;
	}
	if (RequestContext)
	{
		const UWorld* ContextWorld = RequestContext->GetWorld();
		if (ContextWorld && ContextWorld->GetGameInstance() && ContextWorld->GetGameInstance() != GameInstance)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its World belongs to a different Game Instance."));
			return false;
		}
	}

	AActor* ContextActor = Cast<AActor>(RequestContext);
	if (!ContextActor)
	{
		if (const UActorComponent* ContextComponent = Cast<UActorComponent>(RequestContext))
		{
			ContextActor = ContextComponent->GetOwner();
		}
	}

	TSet<APlayerController*> AssociatedControllers;
	TSet<AActor*> VisitedActors;
	for (AActor* Actor = ContextActor; IsValid(Actor) && !VisitedActors.Contains(Actor); Actor = Actor->GetOwner())
	{
		VisitedActors.Add(Actor);
		if (APlayerController* PlayerController = Cast<APlayerController>(Actor))
		{
			if (IsValid(PlayerController)) AssociatedControllers.Add(PlayerController);
		}
		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			if (APlayerController* PlayerController = Cast<APlayerController>(Pawn->GetController()))
			{
				if (IsValid(PlayerController)) AssociatedControllers.Add(PlayerController);
			}
		}
		if (APlayerController* InstigatorController = Cast<APlayerController>(Actor->GetInstigatorController()))
		{
			if (IsValid(InstigatorController)) AssociatedControllers.Add(InstigatorController);
		}
	}

	if (AssociatedControllers.Num() > 1)
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its actor context resolves to multiple PlayerControllers."));
		return false;
	}
	if (AssociatedControllers.Num() == 1)
	{
		APlayerController* PlayerController = *AssociatedControllers.CreateConstIterator();
		if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || PlayerController->GetGameInstance() != GameInstance)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: its actor context does not resolve to a local player in this Game Instance."));
			return false;
		}
		OutLocalPlayer = PlayerController->GetLocalPlayer();
		if (!OutLocalPlayer)
		{
			UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: the resolved local PlayerController has no LocalPlayer."));
			return false;
		}
		return true;
	}

	const TArray<ULocalPlayer*>& LocalPlayers = GameInstance->GetLocalPlayers();
	if (LocalPlayers.Num() != 1 || !IsValid(LocalPlayers[0]))
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: no player context was supplied and the Game Instance does not have exactly one LocalPlayer."));
		return false;
	}
	OutLocalPlayer = LocalPlayers[0];
	return true;
}

bool UGKitPresentationSubsystem::ResolveUIContext(
	UObject* RequestContext,
	APlayerController* ExplicitPlayerController,
	ULocalPlayer*& OutLocalPlayer,
	UGKitUIRootWidget*& OutRoot) const
{
	OutRoot = nullptr;
	if (!ResolveLocalPlayer(RequestContext, ExplicitPlayerController, OutLocalPlayer))
	{
		return false;
	}

	UGKitUIFlowSubsystem* Flow = OutLocalPlayer->GetSubsystem<UGKitUIFlowSubsystem>();
	if (!Flow)
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request failed: the resolved LocalPlayer has no UI Flow subsystem."));
		return false;
	}

	OutRoot = Flow->GetActiveUIRoot();
	if (!IsValid(OutRoot))
	{
		UE_LOG(LogGKitPresentation, Warning, TEXT("Presentation request was not accepted: the resolved LocalPlayer has no registered active UI Root."));
		return false;
	}
	return true;
}

bool UGKitPresentationSubsystem::PresentNotification(
	UObject* RequestContext,
	const FText& Text,
	const float DisplayTimeSeconds,
	APlayerController* ExplicitPlayerController)
{
	FGKitNotificationRequest Request;
	Request.Text = Text;
	Request.DisplayTimeSeconds = FMath::Max(0.0f, DisplayTimeSeconds);
	return PresentNotificationRequest(RequestContext, Request, ExplicitPlayerController);
}

bool UGKitPresentationSubsystem::PresentNotificationRequest(
	UObject* RequestContext,
	const FGKitNotificationRequest& Request,
	APlayerController* ExplicitPlayerController)
{
	ULocalPlayer* LocalPlayer = nullptr;
	UGKitUIRootWidget* Root = nullptr;
	if (!ResolveUIContext(RequestContext, ExplicitPlayerController, LocalPlayer, Root)) return false;
	FGKitNotificationRequest SanitizedRequest = Request;
	SanitizedRequest.DisplayTimeSeconds = FMath::Max(0.0f, SanitizedRequest.DisplayTimeSeconds);
	return Root->TryEnqueueNotification(SanitizedRequest);
}

bool UGKitPresentationSubsystem::PresentTutorialHint(
	UObject* RequestContext,
	const FText& Hint,
	APlayerController* ExplicitPlayerController)
{
	ULocalPlayer* LocalPlayer = nullptr;
	UGKitUIRootWidget* Root = nullptr;
	if (!ResolveUIContext(RequestContext, ExplicitPlayerController, LocalPlayer, Root))
	{
		return false;
	}
	Root->PresentTutorialHint(Hint);
	return true;
}

bool UGKitPresentationSubsystem::PresentConditionBark(
	UObject* RequestContext,
	const FText& Bark,
	APlayerController* ExplicitPlayerController)
{
	ULocalPlayer* LocalPlayer = nullptr;
	UGKitUIRootWidget* Root = nullptr;
	if (!ResolveUIContext(RequestContext, ExplicitPlayerController, LocalPlayer, Root))
	{
		return false;
	}
	Root->PresentConditionBark(Bark);
	return true;
}

bool UGKitPresentationSubsystem::PresentInteractionView(
	UObject* RequestContext,
	const FGKitInteractionPresentationData& Data,
	APlayerController* ExplicitPlayerController)
{
	ULocalPlayer* LocalPlayer = nullptr;
	UGKitUIRootWidget* Root = nullptr;
	return ResolveUIContext(RequestContext, ExplicitPlayerController, LocalPlayer, Root)
		&& Root->PresentInteractionView(Data);
}

bool UGKitPresentationSubsystem::RequestScreen(
	UObject* RequestContext,
	const FGKitWindowRequest& Request,
	APlayerController* ExplicitPlayerController)
{
	ULocalPlayer* LocalPlayer = nullptr;
	UGKitUIRootWidget* Root = nullptr;
	if (!ResolveUIContext(RequestContext, ExplicitPlayerController, LocalPlayer, Root))
	{
		return false;
	}

	UGKitUIFlowSubsystem* Flow = LocalPlayer->GetSubsystem<UGKitUIFlowSubsystem>();
	return Flow && IsValid(Flow->OpenWindow(Request));
}

UGKitPresentationSubsystem* UGKitPresentationBlueprintLibrary::GetPresentation(UObject* WorldContextObject)
{
	if (WorldContextObject && !IsValid(WorldContextObject)) return nullptr;
	if (UGameInstance* ContextGameInstance = Cast<UGameInstance>(WorldContextObject))
	{
		return ContextGameInstance->GetSubsystem<UGKitPresentationSubsystem>();
	}
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UGKitPresentationSubsystem>() : nullptr;
}
