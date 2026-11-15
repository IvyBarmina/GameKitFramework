#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GKitProjectMapTemplateLibrary.generated.h"

/** Explicit Editor actions for creating plugin map templates and the project-owned Application Config. */
UCLASS()
class GAMEKITFRAMEWORKEDITOR_API UGKitProjectMapTemplateLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="GKit|Project Maps")
	static FText CreatePluginMapTemplates();

 UFUNCTION(BlueprintCallable, Category="GKit|Project Configuration")
 static FText InitializeProjectApplicationConfig();
};
