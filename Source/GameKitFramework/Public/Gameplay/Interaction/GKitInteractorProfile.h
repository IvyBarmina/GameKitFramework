#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/DataAsset.h"
#include "GKitInteractorProfile.generated.h"

UENUM(BlueprintType)
enum class EGKitInteractionTraceSource : uint8
{
	Cursor,
	SceneComponent,
	PlayerView UMETA(DisplayName="Player View", ToolTip="Trace from the owning Pawn's local PlayerController viewpoint, including camera blends.")
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractionTraceLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace")
	EGKitInteractionTraceSource Source = EGKitInteractionTraceSource::Cursor;

	/** Selects a SceneComponent from the owning Actor's component hierarchy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.SceneComponent", EditCondition="Source == EGKitInteractionTraceSource::SceneComponent"))
	FComponentReference SourceComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace", meta=(ClampMin="0.0", EditCondition="bEnabled"))
	float Distance = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace", meta=(EditCondition="bEnabled"))
	TEnumAsByte<ECollisionChannel> CollisionChannel = ECC_Visibility;

	/** Draw each attempted trace in the world. Hits are green; misses are red. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace", meta=(DisplayName="Debug Draw Trace", ToolTip="Draws the trace ray in the world while this layer is active. Green indicates a hit; red indicates a miss.", EditCondition="bEnabled"))
	bool bDebugDrawTrace = false;

	/** When true, an out-of-range trace target uses Remote actions. When false, Trace uses Direct actions without distance checks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace", meta=(EditCondition="bEnabled"))
	bool bHandleOutOfProximityAsRemote = true;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitProximityDirectLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Direct")
	bool bEnabled = true;

	/** Broad-phase query radius. The Interactable's Proximity and action RequiredRange remain authoritative. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Direct", meta=(ClampMin="0.0", EditCondition="bEnabled"))
	float SearchRadius = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Direct", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.SceneComponent", EditCondition="bEnabled"))
	FComponentReference InteractionOrigin;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitProximityHintLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Hint")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Hint", meta=(ClampMin="0.0", EditCondition="bEnabled"))
	float HintRadius = 700.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Hint", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.SceneComponent", EditCondition="bEnabled"))
	FComponentReference InteractionOrigin;

	/** Suppress this object's hint callback while the same object owns Focus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Hint", meta=(EditCondition="bEnabled"))
	bool bHideHintWhenFocused = true;
};

/** Runtime-copyable authoring context. Changing it does not mutate a shared profile asset. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInteractorContext
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Trace")
	FGKitInteractionTraceLayer Trace;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Direct")
	FGKitProximityDirectLayer ProximityDirect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Proximity Hint")
	FGKitProximityHintLayer ProximityHint;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|General", meta=(ClampMin="0.01"))
	float RefreshInterval = 0.08f;
};

/** Reusable targeting-layer configuration. Interactors copy this value and may override it at runtime. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInteractorProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit")
	FGKitInteractorContext Context;
};
