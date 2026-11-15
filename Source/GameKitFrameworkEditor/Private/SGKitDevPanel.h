#pragma once

#include "CoreMinimal.h"
#include "Lighting/GKitLightingEditorTools.h"
#include "Widgets/SCompoundWidget.h"

class AActor;
class SHorizontalBox;
class UGKitApplicationConfig;
class UGKitInputProfile;
class SWidgetSwitcher;
class SVerticalBox;
class UWorld;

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
	TSharedRef<SWidget> BuildLightingActorRow(EGKitLightingType Type);
	TSharedRef<SWidget> BuildLightingActorPicker(EGKitLightingType Type);
	TSharedRef<SWidget> BuildLightingCandidateMenu(EGKitLightingType Type);
	TSharedRef<SWidget> MakeCompactLightingButton(const FText& Label, const FText& ToolTip, FOnClicked OnClicked, bool bEnabled) const;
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
	void ScheduleLightingRefresh();
	bool HandleDeferredLightingRefresh(float DeltaTime);
	void RefreshLightingRows(bool bClearReportIfTargetChanged = true);
	void RefreshLightingReport();
	void ClearLightingReport(const FText& StatusMessage);
	FText GetLightingStatusText(EGKitLightingType Type) const;
	FText GetLightingActorNameText(EGKitLightingType Type) const;
	void AddLightingReportCell(TSharedRef<SHorizontalBox> Row, const FText& Value, float Width, const FText& ToolTip, bool bDifferent = false) const;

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
	FReply OnCreatePluginMapTemplatesClicked();
	FReply OnInitializeProjectApplicationConfigClicked();
	FReply OnOpenProjectRenderingSettingsClicked();
	FReply OnApplyRenderingBaselineClicked();
	FReply OnOpenDefaultLightingPresetClicked();
	FReply OnRefreshLightingClicked();
	FReply OnCheckLightingSettingsClicked(EGKitLightingType Type);
	FReply OnSetupLightingSettingsClicked(EGKitLightingType Type);
	FReply OnCreateLightingActorClicked(EGKitLightingType Type);
	FReply OnSelectLightingActorClicked(EGKitLightingType Type);
	FReply OnSelectSpecificLightingActorClicked(EGKitLightingType Type, TWeakObjectPtr<AActor> Actor);
	void OnShowAllLightingPropertiesChanged(ECheckBoxState NewState);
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
	bool CanStartMCP() const;
	bool CanStopMCP() const;
	void OnEditorSelectionChanged(UObject* NewSelection);
	void OnLevelActorListChanged();
	void OnLevelActorAdded(AActor* Actor);
	void OnLevelActorDeleted(AActor* Actor);
	void OnMapOpened(const FString& Filename, bool bAsTemplate);
	FText GetLastActionMessage() const { return LastActionMessage; }

	TSharedPtr<SWidgetSwitcher> TabSwitcher;
	TSharedPtr<SVerticalBox> LightingRowsBox;
	TSharedPtr<SVerticalBox> LightingReportBox;
	ETab ActiveTab = ETab::General;
	FText LastActionMessage;
	FText LightingReportStatusMessage;
	FGKitLightingOperationResult LightingCheckReport;
	TWeakObjectPtr<AActor> LightingReportTarget;
	TMap<EGKitLightingType, FGKitLightingActorStatus> LightingStatuses;
	FDelegateHandle EditorSelectionChangedHandle;
	FDelegateHandle MapOpenedHandle;
	FDelegateHandle LevelActorAddedHandle;
	FDelegateHandle LevelActorDeletedHandle;
	FDelegateHandle LevelActorListChangedHandle;
	bool bHasLightingCheckReport = false;
	bool bShowAllLightingProperties = false;
	bool bLightingRefreshQueued = false;
};
