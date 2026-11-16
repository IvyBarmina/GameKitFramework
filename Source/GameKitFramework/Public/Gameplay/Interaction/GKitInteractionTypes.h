#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "GKitInteractionTypes.generated.h"

UENUM(BlueprintType)
enum class EGKitInteractionSlot : uint8
{
	Primary,
	Secondary
};

/** Input origin is kept separate so Press/Release consumers can match the original lane. */
UENUM(BlueprintType)
enum class EGKitInteractionInputSource : uint8
{
	Direct,
	Cursor
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractionAction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	EGKitInteractionSlot Slot = EGKitInteractionSlot::Primary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FGameplayTag ActionTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bAvailable = true;

	/** Per-action limit, additionally constrained by the object's Proximity when it is authored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction", meta=(ClampMin="0.0"))
	float RequiredRange = 180.0f;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractionProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bFocus = false;

	/** Enables the independent proximity Hint lifecycle and OnHintGained/OnHintLost callbacks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bHint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bRemote = false;

	/** Negative leaves ordinary range to each action; zero disables ordinary interaction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction", meta=(ClampMin="-1.0"))
	float Proximity = -1.0f;

	/** Optional target-side distance origin. Actor Location is used when unset or invalid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FComponentReference InteractionOrigin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bHidePrompts = false;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractableSlotConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FGameplayTag ActionTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Interaction")
	bool bAvailable = true;
};

/** Semantic snapshot for authored interaction presentation. It contains no input or widget references. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractionPresentationData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	bool bShowDisplayName = false;

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	bool bShowPrimary = false;

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	FText PrimaryLabel;

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	bool bShowSecondary = false;

	UPROPERTY(BlueprintReadOnly, Category="GKit|Interaction|Presentation")
	FText SecondaryLabel;

	bool IsVisible() const
	{
		return bShowDisplayName || bShowPrimary || bShowSecondary;
	}
};
