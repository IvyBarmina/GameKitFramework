#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "GKitApplicationConfigLibrary.generated.h"

class UGKitApplicationConfig;

UCLASS()
class GAMEKITFRAMEWORK_API UGKitApplicationConfigLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Explicitly loads the configured Application Config. Returns nullptr if it is unassigned or cannot load. */
	UFUNCTION(BlueprintCallable, Category="GameKit|Configuration", meta=(DisplayName="Load Default Application Config"))
	static UGKitApplicationConfig* LoadDefaultApplicationConfig();
};
