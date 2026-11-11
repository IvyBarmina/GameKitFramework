#include "Modules/ModuleManager.h"

#include "Framework/Commands/Commands.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/Docking/TabManager.h"
#include "SGKitDevPanel.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "FGameKitFrameworkEditorModule"

namespace
{
	const FName GKitDevToolsTabId(TEXT("GameKitFramework.DevTools"));

	class FGKitDevToolsCommands final : public TCommands<FGKitDevToolsCommands>
	{
	public:
		FGKitDevToolsCommands()
			: TCommands<FGKitDevToolsCommands>(
				TEXT("GameKitFrameworkDevTools"),
				LOCTEXT("GKitDevToolsContext", "GameKit Framework Dev Tools"),
				NAME_None,
				FAppStyle::GetAppStyleSetName())
		{
		}

		virtual void RegisterCommands() override
		{
			UI_COMMAND(OpenDevTools, "GKit Dev Tools", "Open the GameKit Framework developer panel.", EUserInterfaceActionType::Button, FInputChord());
		}

		TSharedPtr<FUICommandInfo> OpenDevTools;
	};
}

class FGameKitFrameworkEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGKitDevToolsCommands::Register();
		PluginCommands = MakeShared<FUICommandList>();
		PluginCommands->MapAction(
			FGKitDevToolsCommands::Get().OpenDevTools,
			FExecuteAction::CreateRaw(this, &FGameKitFrameworkEditorModule::OpenDevTools));

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			GKitDevToolsTabId,
			FOnSpawnTab::CreateRaw(this, &FGameKitFrameworkEditorModule::OnSpawnPluginTab))
			.SetDisplayName(LOCTEXT("GKitDevToolsTabTitle", "GKit Dev Tools"))
			.SetMenuType(ETabSpawnerMenuType::Enabled);

		UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FGameKitFrameworkEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);

		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(GKitDevToolsTabId);
		PluginCommands.Reset();
		FGKitDevToolsCommands::Unregister();
	}

private:
	TSharedRef<SDockTab> OnSpawnPluginTab(const FSpawnTabArgs& SpawnTabArgs)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SGKitDevPanel)
			];
	}

	void OpenDevTools()
	{
		FGlobalTabmanager::Get()->TryInvokeTab(GKitDevToolsTabId);
	}

	void RegisterMenus()
	{
		if (!PluginCommands.IsValid())
		{
			return;
		}

		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
		FToolMenuSection& Section = ToolsMenu->FindOrAddSection(TEXT("GameKitFramework"));
		Section.AddMenuEntryWithCommandList(FGKitDevToolsCommands::Get().OpenDevTools, PluginCommands);
	}

	TSharedPtr<FUICommandList> PluginCommands;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FGameKitFrameworkEditorModule, GameKitFrameworkEditor)
