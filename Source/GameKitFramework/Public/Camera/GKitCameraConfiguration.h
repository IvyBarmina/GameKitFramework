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

	UGKitCameraContextDefinition* FindContext(UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const;
};
