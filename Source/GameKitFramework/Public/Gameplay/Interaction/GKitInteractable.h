#pragma once

#include "CoreMinimal.h"
#include "Gameplay/Interaction/GKitInteractionTypes.h"
#include "UObject/Interface.h"
#include "GKitInteractable.generated.h"

UINTERFACE(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInteractable : public UInterface
{
	GENERATED_BODY()
};

/** World-facing contract for ordinary interaction. The provider may be an Actor or ActorComponent. */
class GAMEKITFRAMEWORK_API IGKitInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction")
	void GetInteractionActions(AActor* Interactor, TArray<FGKitInteractionAction>& OutActions) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction")
	bool ExecuteInteraction(AActor* Interactor, EGKitInteractionSlot Slot);
};

UINTERFACE(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInteractableContext : public UInterface
{
	GENERATED_BODY()
};

/** Optional object context for name/focus and the separate Remote action lane. */
class GAMEKITFRAMEWORK_API IGKitInteractableContext
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction")
	void GetInteractionProfile(AActor* Interactor, FGKitInteractionProfile& OutProfile) const;

	/** Remote action ranges are ignored; remote eligibility is cursor/pointer gated. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction|Remote")
	void GetRemoteInteractionActions(AActor* Interactor, TArray<FGKitInteractionAction>& OutActions) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction|Remote")
	bool ExecuteRemoteInteraction(AActor* Interactor, EGKitInteractionSlot Slot);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction|Focus")
	void NotifyInteractionFocusChanged(AActor* Interactor, bool bFocused);

	/** Proximity hint is independent of Focus and interaction availability. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Interaction|Hint")
	void NotifyInteractionHintChanged(AActor* Interactor, bool bHinted);
};
