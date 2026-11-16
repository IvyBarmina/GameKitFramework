#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "GKitInteractionViewWidget.generated.h"

/** Passive UMG presentation for semantic interaction data. It owns neither targeting nor input. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitInteractionViewWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	FGKitInteractionPresentationData CurrentInteractionView;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Presentation", meta=(DisplayName="Set Interaction View Data"))
	void SetInteractionViewData(const FGKitInteractionPresentationData& ViewData);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|Interaction|Presentation", meta=(DisplayName="Interaction View Data Changed"))
	void OnInteractionViewDataChanged(const FGKitInteractionPresentationData& ViewData);
};
