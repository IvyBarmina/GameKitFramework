#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GKitProjectSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="GameKit Framework"))
class GAMEKITFRAMEWORK_API UGKitProjectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGKitProjectSettings();

	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(DisplayName="Default project folder '../Game/'", ToolTip="Name of the project content folder mounted under /Game/. The full virtual path is assembled automatically."))
	FString ProjectContentFolderName;

	FString GetProjectContentRoot() const;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
	virtual FName GetSectionName() const override { return TEXT("GameKitFramework"); }
};
