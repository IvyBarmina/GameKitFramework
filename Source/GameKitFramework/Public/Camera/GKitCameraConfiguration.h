#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Camera/GKitCameraContextDefinition.h"
#include "GKitCameraConfiguration.generated.h"

/** Registry of available camera contexts. Each entry is authored as a separate Data Asset. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitCameraConfiguration : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Default Context", ToolTip="Context used when the local Player Camera Manager starts."))
	TObjectPtr<UGKitCameraContextDefinition> DefaultContext = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Registered Contexts", ToolTip="Unique context assets that may be requested at runtime."))
	TArray<TObjectPtr<UGKitCameraContextDefinition>> Contexts;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Maximum Idle Runtime Rigs", ClampMin="0", ToolTip="Maximum number of inactive, unreferenced runtime rigs retained for reuse. Active ViewTargets, pending blends, and request handles are never evicted. Zero disables idle caching."))
	int32 MaximumIdleRuntimeRigs = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Runtime Rig Idle Timeout", ClampMin="0.0", Units="s", ToolTip="Destroys an inactive, unreferenced runtime rig after this many seconds. Zero disables timeout cleanup; the idle count limit still applies."))
	float RuntimeRigIdleTimeoutSeconds = 90.0f;

	UGKitCameraContextDefinition* FindContext(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const;
};
