#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UGKitApplicationConfig;
class UGKitInputProfile;
class SWidgetSwitcher;
class UWorld;
enum class EGKitLightingType : uint8;

class SGKitDevPanel final : public SCompoundWidget
{
public:
	enum class ETab : uint8
	{
		General,
		UI,
		MCP
	};

	SLATE_BEGIN_ARGS(SGKitDevPanel) {}
	SLATE_END_ARGS()

	virtual ~SGKitDevPanel() override;
	void Construct(const FArguments& InArgs);

private:
	UGKitApplicationConfig* ResolveApplicationConfig() const;
	UGKitInputProfile* ResolveInputProfile() const;
	TSharedRef<SWidget> BuildRouteShortcuts();
	TSharedRef<SWidget> BuildGeneralTab();
	TSharedRef<SWidget> BuildUITab();
	TSharedRef<SWidget> BuildMCPTab();
	TSharedRef<SWidget> BuildLightingTypeSection(const FText& Title, const FText& CheckLabel, const FText& SetupLabel, EGKitLightingType Type);
	TSharedRef<SWidget> MakeLightingActionButton(const FText& Label, const FText& ToolTip, FOnClicked OnClicked, EGKitLightingType Type) const;
	TSharedRef<SWidget> MakeTabButton(const FText& Label, ETab Tab);
	TSharedRef<SWidget> MakeExpandableSection(const FText& Title, TSharedRef<SWidget> Content, bool bInitiallyCollapsed = false) const;
	TSharedRef<SWidget> MakeActionButton(const FText& Label, const FText& ToolTip, FOnClicked OnClicked) const;
	ECheckBoxState GetTabCheckState(ETab Tab) const;
	void OnTabCheckStateChanged(ECheckBoxState NewState, ETab Tab);
	bool OpenAsset(UObject* Asset, const FText& Description);
	bool OpenSoftAsset(const FSoftObjectPath& AssetPath, const FText& Description);
	bool OpenBlueprintClass(const FSoftObjectPath& ClassPath, const FText& Description);
	bool OpenPluginAsset(const FString& RelativeObjectPath, const FText& Description);
	bool OpenPluginBlueprint(const FString& RelativeObjectPath, const FText& Description);
	void ReportAction(const FText& Message, bool bSuccess);

	FReply OnOpenApplicationConfigClicked();
	FReply OnOpenScreenRegistryClicked();
	FReply OnOpenFrontendMapClicked();
	FReply OnOpenLoadingMapClicked();
	FReply OnOpenDefaultGameMapClicked();
	FReply OnOpenFrontendRootClicked();
	FReply OnOpenGameRootClicked();
	FReply OnOpenTransitionOverlayClicked();
	FReply OnOpenLoadingPresentationClicked();
	FReply OnOpenRouteClicked(FString RouteTag);
	FReply OnOpenProjectSettingsClicked();
	FReply OnOpenProjectRenderingSettingsClicked();
	FReply OnApplyRenderingBaselineClicked();
	FReply OnOpenDefaultLightingPresetClicked();
	FReply OnCheckLightingSettingsClicked(EGKitLightingType Type);
	FReply OnSetupLightingSettingsClicked(EGKitLightingType Type);
	FReply OnOpenInputProfileClicked();
	FReply OnOpenPlayerControllerBlueprintClicked();
	FReply OnOpenCharacterBlueprintClicked();
	FReply OnOpenGameModeBlueprintClicked();
	FReply OnOpenGameplayMappingContextClicked();
	FReply OnOpenUIMappingContextClicked();
	FReply OnOpenLoadingMappingContextClicked();
	FReply OnOpenInspectMappingContextClicked();
	FReply OnOpenCommonInputDataClicked();
	FReply OnStartMCPClicked();
	FReply OnStopMCPClicked();

	FText GetMCPStatusText() const;
	FText GetMCPPortText() const;
	FText GetLightingSelectionStatusText() const;
	FText GetLastLightingResultText() const;
	bool CanStartMCP() const;
	bool CanStopMCP() const;
	bool CanRunLightingOperation(EGKitLightingType Type) const;
	void OnEditorSelectionChanged(UObject* NewSelection);
	FText GetLastActionMessage() const { return LastActionMessage; }

	TSharedPtr<SWidgetSwitcher> TabSwitcher;
	ETab ActiveTab = ETab::General;
	FText LastActionMessage;
	FText LastLightingResultMessage;
	FDelegateHandle EditorSelectionChangedHandle;
};
