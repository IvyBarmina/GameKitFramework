#include "GameKitFramework.h"

#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitGameplayTags, Log, All);

void FGameKitFrameworkModule::StartupModule()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("GameKitFramework"));
	if (!Plugin.IsValid())
	{
		UE_LOG(LogGKitGameplayTags, Error, TEXT("Cannot register GKit Screen Registry tags: GameKitFramework plugin was not found."));
		return;
	}

	const FString TagsDirectory = FPaths::Combine(Plugin->GetContentDir(), TEXT("Data/Configuration"));
	const FString TagsFilename = FPaths::Combine(TagsDirectory, TEXT("ScreenRegistryTags.ini"));
	if (!IFileManager::Get().FileExists(*TagsFilename))
	{
		UE_LOG(LogGKitGameplayTags, Warning, TEXT("Default GKit Screen Registry tag source is missing: %s"), *TagsFilename);
	}
	UGameplayTagsManager::Get().AddTagIniSearchPath(TagsDirectory);
}

void FGameKitFrameworkModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FGameKitFrameworkModule, GameKitFramework)
