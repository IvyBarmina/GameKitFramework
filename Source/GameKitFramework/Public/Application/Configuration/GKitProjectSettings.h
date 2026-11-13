#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GKitProjectSettings.generated.h"

class UGKitApplicationConfig;
class UGKitInputProfile;

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="GameKit Framework"))
class GAMEKITFRAMEWORK_API UGKitProjectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGKitProjectSettings();

	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(DisplayName="Default project folder '../Game/'", ToolTip="Name of the project content folder mounted under /Game/. The full virtual path is assembled automatically."))
	FString ProjectContentFolderName;

	UPROPERTY(Config, EditAnywhere, Category="Global", meta=(DisplayName="Default Application Config", AllowedClasses="/Script/GameKitFramework.GKitApplicationConfig"))
	TSoftObjectPtr<UGKitApplicationConfig> DefaultApplicationConfig;

	UPROPERTY(Config, EditAnywhere, Category="Input", meta=(DisplayName="GKit Default Input Profile", AllowedClasses="/Script/GameKitFramework.GKitInputProfile", ToolTip="Fallback input profile used when the active Application Config does not assign one."))
	TSoftObjectPtr<UGKitInputProfile> DefaultInputProfile;

	FString GetProjectContentRoot() const;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
	virtual FName GetSectionName() const override { return TEXT("GameKitFramework"); }
};
