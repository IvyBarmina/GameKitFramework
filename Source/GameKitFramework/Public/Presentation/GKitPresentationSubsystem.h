#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "Presentation/UI/GKitNotificationViewWidget.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GKitPresentationSubsystem.generated.h"

class APlayerController;
class UGKitUIRootWidget;
class UGKitWindowWidget;

/** Resolves a local player's registered UI Root for each request and forwards presentation commands. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitPresentationSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Notifications", meta=(DefaultToSelf="RequestContext"))
	bool PresentNotification(UObject* RequestContext, const FText& Text, float DisplayTimeSeconds = 3.0f, APlayerController* ExplicitPlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Notifications", meta=(DefaultToSelf="RequestContext"))
	bool PresentNotificationRequest(UObject* RequestContext, const FGKitNotificationRequest& Request, APlayerController* ExplicitPlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Tutorial", meta=(DefaultToSelf="RequestContext"))
	bool PresentTutorialHint(UObject* RequestContext, const FText& Hint, APlayerController* ExplicitPlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Condition", meta=(DefaultToSelf="RequestContext"))
	bool PresentConditionBark(UObject* RequestContext, const FText& Bark, APlayerController* ExplicitPlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Interaction", meta=(DefaultToSelf="RequestContext"))
	bool PresentInteractionView(UObject* RequestContext, const FGKitInteractionPresentationData& Data, APlayerController* ExplicitPlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Presentation|Screens", meta=(DefaultToSelf="RequestContext"))
	bool RequestScreen(UObject* RequestContext, const FGKitWindowRequest& Request, APlayerController* ExplicitPlayerController = nullptr);

private:
	bool ResolveUIContext(UObject* RequestContext, APlayerController* ExplicitPlayerController, class ULocalPlayer*& OutLocalPlayer, UGKitUIRootWidget*& OutRoot) const;
	bool ResolveLocalPlayer(UObject* RequestContext, APlayerController* ExplicitPlayerController, class ULocalPlayer*& OutLocalPlayer) const;
};

/** Stateless Blueprint accessor; all routing remains in UGKitPresentationSubsystem. */
UCLASS()
class GAMEKITFRAMEWORK_API UGKitPresentationBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="GKit|Presentation", meta=(WorldContext="WorldContextObject", DisplayName="Get Presentation"))
	static UGKitPresentationSubsystem* GetPresentation(UObject* WorldContextObject);
};
