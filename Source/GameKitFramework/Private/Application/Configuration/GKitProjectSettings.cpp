#include "Application/Configuration/GKitProjectSettings.h"

#include "Input/GKitInputProfile.h"
#include "Misc/App.h"

UGKitProjectSettings::UGKitProjectSettings()
{
	const FString ProjectName = FApp::GetProjectName();
	ProjectContentFolderName = ProjectName;

	// This is a soft reference only; InputRouter resolves it at runtime and projects may override it in config.
	DefaultInputProfile = TSoftObjectPtr<UGKitInputProfile>(FSoftObjectPath(
		TEXT("/GameKitFramework/Input/Profiles/DA_GKitInputProfile_Default.DA_GKitInputProfile_Default")));
}

FString UGKitProjectSettings::GetProjectContentRoot() const
{
	FString FolderName = ProjectContentFolderName;
	FolderName.TrimStartAndEndInline();
	FolderName.ReplaceInline(TEXT("\\"), TEXT("/"));
	FolderName.RemoveFromStart(TEXT("/"));
	FolderName.RemoveFromEnd(TEXT("/"));

	return FolderName.IsEmpty()
		? TEXT("/Game/")
		: FString::Printf(TEXT("/Game/%s/"), *FolderName);
}
