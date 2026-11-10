#include "Application/Configuration/GKitProjectSettings.h"

#include "Misc/App.h"

UGKitProjectSettings::UGKitProjectSettings()
{
	const FString ProjectName = FApp::GetProjectName();
	ProjectContentFolderName = ProjectName;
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
