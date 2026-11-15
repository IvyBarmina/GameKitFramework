#include "SGKitDevPanel.h"

#include "Application/Composition/GKitApplicationSubsystem.h"
#include "Application/Configuration/GKitApplicationConfig.h"
#include "Application/Configuration/GKitApplicationConfigLibrary.h"
#include "Application/Configuration/GKitProjectSettings.h"
#include "Containers/Ticker.h"
#include "Input/GKitInputProfile.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/Selection.h"
#include "Interfaces/IPluginManager.h"
#include "ISettingsModule.h"
#include "Lighting/GKitLightingEditorTools.h"
#include "ProjectInitialization/GKitProjectMapTemplateLibrary.h"
#include "Modules/ModuleManager.h"
#include "Presentation/UI/GKitScreenRegistry.h"
#include "Rendering/GKitRenderingBaseline.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_GKIT_MCP
#include "IModelContextProtocolModule.h"
#include "ModelContextProtocolServer.h"
#include "ModelContextProtocolSettings.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogGKitDevTools, Log, All);

namespace
{
	FText GetRouteLabel(const FGKitScreenRoute& Route)
	{
		const FString RouteTag = Route.Route.ToString();
		const FString GeneratedTagLabel = RouteTag.Replace(TEXT("."), TEXT("-"));
		FString Label = Route.DisplayName;
		if (Label.IsEmpty()
			|| Label.Equals(RouteTag, ESearchCase::IgnoreCase)
			|| Label.Equals(GeneratedTagLabel, ESearchCase::IgnoreCase))
		{
			int32 LastSeparatorIndex = INDEX_NONE;
			Label = RouteTag.FindLastChar(TEXT('.'), LastSeparatorIndex)
				? RouteTag.RightChop(LastSeparatorIndex + 1)
				: RouteTag;
		}
		return FText::FromString(Label);
	}

#if WITH_GKIT_MCP
	bool IsMCPPluginEnabled()
	{
		const TSharedPtr<IPlugin> MCPPlugin = IPluginManager::Get().FindPlugin(TEXT("ModelContextProtocol"));
		return MCPPlugin.IsValid() && MCPPlugin->IsEnabled();
	}

	IModelContextProtocolModule* GetLoadedMCPModule()
	{
		return IModelContextProtocolModule::Get();
	}

	const FModelContextProtocolServer* GetMCPServer()
	{
		if (IModelContextProtocolModule* MCP = GetLoadedMCPModule())
		{
			return MCP->GetServer();
		}
		return nullptr;
	}
#endif
}

void SGKitDevPanel::Construct(const FArguments& InArgs)
{
	LightingReportStatusMessage = NSLOCTEXT("GKitDevTools", "LightingReady", "Select a Lighting Actor or create a GKit default Actor, then run Check.");
	EditorSelectionChangedHandle = USelection::SelectionChangedEvent.AddSP(this, &SGKitDevPanel::OnEditorSelectionChanged);
	MapOpenedHandle = FEditorDelegates::OnMapOpened.AddSP(this, &SGKitDevPanel::OnMapOpened);
	if (GEngine)
	{
		LevelActorAddedHandle = GEngine->OnLevelActorAdded().AddSP(this, &SGKitDevPanel::OnLevelActorAdded);
		LevelActorDeletedHandle = GEngine->OnLevelActorDeleted().AddSP(this, &SGKitDevPanel::OnLevelActorDeleted);
	}
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12, 8, 12, 4))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("GKit Dev Tools")))
			.Font(FAppStyle::Get().GetFontStyle("HeadingSmall"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12, 4, 12, 8))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)[MakeTabButton(FText::FromString(TEXT("General")), ETab::General)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)[MakeTabButton(FText::FromString(TEXT("UI")), ETab::UI)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)[MakeTabButton(FText::FromString(TEXT("MCP")), ETab::MCP)]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(FMargin(8, 0, 8, 8))
		[
			SAssignNew(TabSwitcher, SWidgetSwitcher)
			+ SWidgetSwitcher::Slot()[BuildGeneralTab()]
			+ SWidgetSwitcher::Slot()[BuildUITab()]
			+ SWidgetSwitcher::Slot()[BuildMCPTab()]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12, 0, 12, 8))
		[
			SNew(STextBlock)
			.Text(this, &SGKitDevPanel::GetLastActionMessage)
			.AutoWrapText(true)
		]
	];
	TabSwitcher->SetActiveWidgetIndex(static_cast<int32>(ActiveTab));
	RefreshLightingRows(false);
}

SGKitDevPanel::~SGKitDevPanel()
{
	if (EditorSelectionChangedHandle.IsValid())
	{
		USelection::SelectionChangedEvent.Remove(EditorSelectionChangedHandle);
	}
	if (MapOpenedHandle.IsValid())
	{
		FEditorDelegates::OnMapOpened.Remove(MapOpenedHandle);
	}
	if (GEngine)
	{
		if (LevelActorAddedHandle.IsValid())
		{
			GEngine->OnLevelActorAdded().Remove(LevelActorAddedHandle);
		}
		if (LevelActorDeletedHandle.IsValid())
		{
			GEngine->OnLevelActorDeleted().Remove(LevelActorDeletedHandle);
		}
	}
}

TSharedRef<SWidget> SGKitDevPanel::BuildGeneralTab()
{
	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Application")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open Active Application Config")),
							FText::FromString(TEXT("Open the Application Config active in PIE, or the project default when PIE is not running.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenApplicationConfigClicked))
					]
				)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Project Map Templates")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Prepare GKit Map Templates")),
							FText::FromString(TEXT("Create the cleaned plugin map templates from the named CG donor levels. Existing templates are kept unchanged.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnCreatePluginMapTemplatesClicked))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Initialize Project Application Config")),
							FText::FromString(TEXT("Create or use the CG-local DA_GKitApplicationConfig, point it at existing CG maps, and assign it to GKit Project Settings. No maps are duplicated and Project Default Maps are not changed.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnInitializeProjectApplicationConfigClicked))
					],
					true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Maps")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(FText::FromString(TEXT("Load Frontend Map")), FText::FromString(TEXT("Load the configured Frontend map in Unreal Editor. This does not start game travel or PIE.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenFrontendMapClicked))
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(FText::FromString(TEXT("Load Loading Map")), FText::FromString(TEXT("Load the configured Loading map in Unreal Editor. This does not start game travel or PIE.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenLoadingMapClicked))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(FText::FromString(TEXT("Load Default Gameplay Map")), FText::FromString(TEXT("Load the configured default Gameplay map in Unreal Editor. This does not start game travel or PIE.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenDefaultGameMapClicked))
					]
				)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Project Settings")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open GameKit Project Settings")),
							FText::FromString(TEXT("Open the existing GameKit Framework section in Project Settings.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenProjectSettingsClicked))
					],
					true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Input Configuration")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open Input Profile")),
							FText::FromString(TEXT("Open the DefaultInputProfile assigned to the active Application Config.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenInputProfileClicked))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(
								FText::FromString(TEXT("Open Gameplay Mapping Context")),
								FText::FromString(TEXT("Open the GameplayMappingContext assigned to the active Input Profile.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenGameplayMappingContextClicked))
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(
								FText::FromString(TEXT("Open UI Mapping Context")),
								FText::FromString(TEXT("Open the UIMappingContext assigned to the active Input Profile.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenUIMappingContextClicked))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(
								FText::FromString(TEXT("Open Loading Mapping Context")),
								FText::FromString(TEXT("Open the LoadingMappingContext assigned to the active Input Profile.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenLoadingMappingContextClicked))
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(
								FText::FromString(TEXT("Open Inspect Mapping Context")),
								FText::FromString(TEXT("Open the InspectMappingContext assigned to the active Input Profile.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenInspectMappingContextClicked))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open Common Input Data")),
							FText::FromString(TEXT("Open the CommonInputDataClass assigned to the active Input Profile.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenCommonInputDataClicked))
					]
					,
					true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Rendering Configuration")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open Project Rendering Settings")),
							FText::FromString(TEXT("Open Unreal Project Settings for Engine Rendering.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenProjectRenderingSettingsClicked))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Apply Rendering Baseline")),
							FText::FromString(TEXT("Explicitly update the profile-owned Project Rendering keys in DefaultEngine.ini and scalability groups in DefaultScalability.ini. Restart the editor and allow shader permutations to recompile after changes.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnApplyRenderingBaselineClicked))
					],
					true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Level Lighting")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
						[
							MakeActionButton(
								FText::FromString(TEXT("Open Default Lighting Preset")),
								FText::FromString(TEXT("Open the GKit default level-lighting Data Asset for editing.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenDefaultLightingPresetClicked))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(2)
						[
							MakeCompactLightingButton(
								FText::FromString(TEXT("Refresh")),
								FText::FromString(TEXT("Rescan loaded Actors in the current Editor World.")),
								FOnClicked::CreateSP(this, &SGKitDevPanel::OnRefreshLightingClicked),
								true)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SAssignNew(LightingRowsBox, SVerticalBox)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						SAssignNew(LightingReportBox, SVerticalBox)
					],
					true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2)
			[
				MakeExpandableSection(
					FText::FromString(TEXT("Blueprint Composition")),
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open PlayerController Blueprint")),
							FText::FromString(TEXT("Open the GKit PlayerController template containing Input Router and UI Root Host components.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenPlayerControllerBlueprintClicked))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open Character Blueprint")),
							FText::FromString(TEXT("Open the GKit Character template with a camera and Move/Look Enhanced Input bindings.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenCharacterBlueprintClicked))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2)
					[
						MakeActionButton(
							FText::FromString(TEXT("Open GameMode Blueprint")),
							FText::FromString(TEXT("Open the GKit GameMode template that selects the GKit Pawn and PlayerController and registers the Gameplay world role.")),
							FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenGameModeBlueprintClicked))
					],
					true)
			]
		];
}

TSharedRef<SWidget> SGKitDevPanel::BuildLightingActorRow(const EGKitLightingType Type)
{
	FText TypeName;
	switch (Type)
	{
	case EGKitLightingType::DirectionalLight: TypeName = FText::FromString(TEXT("Directional Light")); break;
	case EGKitLightingType::SkyLight: TypeName = FText::FromString(TEXT("SkyLight")); break;
	case EGKitLightingType::SkyAtmosphere: TypeName = FText::FromString(TEXT("Sky Atmosphere")); break;
	case EGKitLightingType::HeightFog: TypeName = FText::FromString(TEXT("Exponential Height Fog")); break;
	case EGKitLightingType::PostProcess: TypeName = FText::FromString(TEXT("Post Process")); break;
	default: TypeName = FText::FromString(TEXT("Lighting")); break;
	}

	const FGKitLightingActorStatus* CachedStatus = LightingStatuses.Find(Type);
	const bool bHasCandidates = CachedStatus && CachedStatus->Candidates.Num() > 1;
	const bool bCanCheck = FGKitLightingEditorTools::CanCheck(Type);
	const bool bCanSetup = FGKitLightingEditorTools::CanSetup(Type);
	const bool bCanSelect = FGKitLightingEditorTools::CanSelect(Type);
	const bool bCanCreate = FGKitLightingEditorTools::CanCreate(Type);

	TSharedRef<SWidget> SelectControl = bHasCandidates
		? BuildLightingActorPicker(Type)
		: MakeCompactLightingButton(
			FText::FromString(TEXT("Select")),
			FText::FromString(TEXT("Select and focus the matching GKit lighting Actor in the active level.")),
			FOnClicked::CreateSP(this, &SGKitDevPanel::OnSelectLightingActorClicked, Type),
			bCanSelect);

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(4, 1))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(TypeName)
				.Font(FAppStyle::Get().GetFontStyle("SmallFont"))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([this, Type]() { return GetLightingStatusText(Type); })
				.Font(FAppStyle::Get().GetFontStyle("SmallFont"))
				.Clipping(EWidgetClipping::ClipToBounds)
				.ToolTipText_Lambda([this, Type]() { return GetLightingActorNameText(Type); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(1)
		[
			MakeCompactLightingButton(
				FText::FromString(TEXT("Check")),
				FText::FromString(TEXT("Compare the resolved Actor with DA_GKitLighting_Default and show property differences below. No settings are changed.")),
				FOnClicked::CreateSP(this, &SGKitDevPanel::OnCheckLightingSettingsClicked, Type),
				bCanCheck)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(1)
		[
			MakeCompactLightingButton(
				FText::FromString(TEXT("Setup")),
				FText::FromString(TEXT("Apply only differing profile settings to the resolved Actor. Location is preserved and Undo is available.")),
				FOnClicked::CreateSP(this, &SGKitDevPanel::OnSetupLightingSettingsClicked, Type),
				bCanSetup)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(1)
		[
			SelectControl
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(1)
		[
			MakeCompactLightingButton(
				FText::FromString(TEXT("Create")),
				FText::FromString(TEXT("Create the missing standard Unreal Lighting Actor at its default offset, in the Lighting folder, with its GKit tag and preset settings. No existing Actor is modified.")),
				FOnClicked::CreateSP(this, &SGKitDevPanel::OnCreateLightingActorClicked, Type),
				bCanCreate)
		];
}

TSharedRef<SWidget> SGKitDevPanel::BuildLightingActorPicker(const EGKitLightingType Type)
{
	return SNew(SBox)
		.MinDesiredWidth(75.0f)
		.HeightOverride(24.0f)
		[
			SNew(SComboButton)
			.HasDownArrow(false)
			.ButtonStyle(FAppStyle::Get(), "Button")
			.ContentPadding(FMargin(3, 1))
			.ToolTipText(FText::FromString(TEXT("Choose a specific matching Actor to select and focus. Setup remains disabled until a single target is selected.")))
			.OnGetMenuContent_Lambda([this, Type]() { return BuildLightingCandidateMenu(Type); })
			.ButtonContent()
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("Select"))).Justification(ETextJustify::Center)
			]
		];
}

TSharedRef<SWidget> SGKitDevPanel::BuildLightingCandidateMenu(const EGKitLightingType Type)
{
	const FGKitLightingActorStatus Status = FGKitLightingEditorTools::GetActorStatus(Type);
	TSharedRef<SVerticalBox> Options = SNew(SVerticalBox);
	TSet<AActor*> AddedActors;
	for (const TWeakObjectPtr<AActor>& Candidate : Status.Candidates)
	{
		AActor* Actor = Candidate.Get();
		if (!IsValid(Actor) || AddedActors.Contains(Actor))
		{
			continue;
		}
		AddedActors.Add(Actor);
		Options->AddSlot().AutoHeight().Padding(1)
		[
			SNew(SButton)
				.HAlign(HAlign_Left)
				.ToolTipText(FText::FromString(Actor->GetPathName()))
				.OnClicked(FOnClicked::CreateSP(this, &SGKitDevPanel::OnSelectSpecificLightingActorClicked, Type, TWeakObjectPtr<AActor>(Actor)))
			[
				SNew(STextBlock).Text(FText::FromString(Actor->GetActorLabel())).AutoWrapText(false)
			]
		];
	}

	if (AActor* Target = Status.TargetActor.Get(); IsValid(Target) && !AddedActors.Contains(Target))
	{
		Options->AddSlot().AutoHeight().Padding(1)
		[
			SNew(SButton)
				.HAlign(HAlign_Left)
				.ToolTipText(FText::FromString(Target->GetPathName()))
				.OnClicked(FOnClicked::CreateSP(this, &SGKitDevPanel::OnSelectSpecificLightingActorClicked, Type, TWeakObjectPtr<AActor>(Target)))
			[
				SNew(STextBlock).Text(FText::FromString(Target->GetActorLabel())).AutoWrapText(false)
			]
		];
	}
	return Options;
}

TSharedRef<SWidget> SGKitDevPanel::MakeCompactLightingButton(const FText& Label, const FText& ToolTip, FOnClicked OnClicked, const bool bEnabled) const
{
	return SNew(SBox)
		.MinDesiredWidth(75.0f)
		.HeightOverride(24.0f)
		[
			SNew(SButton)
				.IsEnabled(bEnabled)
				.OnClicked(OnClicked)
				.HAlign(HAlign_Fill)
				.ContentPadding(FMargin(2, 1))
				.ToolTipText(ToolTip)
			[
				SNew(STextBlock).Text(Label).Justification(ETextJustify::Center).Font(FAppStyle::Get().GetFontStyle("SmallFont")).AutoWrapText(false)
			]
		];
}

TSharedRef<SWidget> SGKitDevPanel::BuildUITab()
{
	TSharedRef<SVerticalBox> TabContent = SNew(SVerticalBox);
	TSharedRef<SVerticalBox> RegistryContent = SNew(SVerticalBox);
	RegistryContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeActionButton(
			FText::FromString(TEXT("Open Screen Registry")),
			FText::FromString(TEXT("Open the Screen Registry assigned to the active Application Config.")),
			FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenScreenRegistryClicked))
	];
	TabContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeExpandableSection(FText::FromString(TEXT("UI Screen Registry")), RegistryContent)
	];

	TSharedRef<SHorizontalBox> RootButtons = SNew(SHorizontalBox);
	RootButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		MakeActionButton(FText::FromString(TEXT("Open Frontend UI Root Blueprint")), FText::FromString(TEXT("Open the FrontendUIRootClass assigned to the active Application Config.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenFrontendRootClicked))
	];
	RootButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		MakeActionButton(FText::FromString(TEXT("Open Gameplay UI Root Blueprint")), FText::FromString(TEXT("Open the GameUIRootClass assigned to the active Application Config.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenGameRootClicked))
	];
	TSharedRef<SVerticalBox> RootContent = SNew(SVerticalBox);
	RootContent->AddSlot().AutoHeight().Padding(2)[RootButtons];
	TabContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeExpandableSection(FText::FromString(TEXT("UI Root Blueprints")), RootContent)
	];

	TSharedRef<SHorizontalBox> PresentationButtons = SNew(SHorizontalBox);
	PresentationButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		MakeActionButton(FText::FromString(TEXT("Open Transition Overlay Blueprint")), FText::FromString(TEXT("Open the TransitionOverlayClass assigned to the active Application Config.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenTransitionOverlayClicked))
	];
	PresentationButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		MakeActionButton(FText::FromString(TEXT("Open Loading Presentation Blueprint")), FText::FromString(TEXT("Open the LoadingPresentationClass assigned to the active Application Config.")), FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenLoadingPresentationClicked))
	];
	TSharedRef<SVerticalBox> PresentationContent = SNew(SVerticalBox);
	PresentationContent->AddSlot().AutoHeight().Padding(2)[PresentationButtons];
	TabContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeExpandableSection(FText::FromString(TEXT("Transition and Loading Blueprints")), PresentationContent)
	];

	TabContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeExpandableSection(FText::FromString(TEXT("Window Routes")), BuildRouteShortcuts())
	];

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(4)[TabContent];
}

TSharedRef<SWidget> SGKitDevPanel::BuildMCPTab()
{
	TSharedRef<SVerticalBox> ServerContent = SNew(SVerticalBox);
	ServerContent->AddSlot().AutoHeight().Padding(4)
	[
		SNew(STextBlock).Text(this, &SGKitDevPanel::GetMCPStatusText)
	];
	ServerContent->AddSlot().AutoHeight().Padding(4)
	[
		SNew(STextBlock).Text(this, &SGKitDevPanel::GetMCPPortText)
	];

	TSharedRef<SHorizontalBox> ServerButtons = SNew(SHorizontalBox);
	ServerButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		SNew(SButton)
		.ToolTipText(FText::FromString(TEXT("Start the Unreal MCP server using its configured port and URL path.")))
		.IsEnabled(this, &SGKitDevPanel::CanStartMCP)
		.OnClicked(FOnClicked::CreateSP(this, &SGKitDevPanel::OnStartMCPClicked))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Start MCP Server"))).Justification(ETextJustify::Center)
		]
	];
	ServerButtons->AddSlot().FillWidth(1.0f).Padding(2)
	[
		SNew(SButton)
		.ToolTipText(FText::FromString(TEXT("Stop the running Unreal MCP server.")))
		.IsEnabled(this, &SGKitDevPanel::CanStopMCP)
		.OnClicked(FOnClicked::CreateSP(this, &SGKitDevPanel::OnStopMCPClicked))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Stop MCP Server"))).Justification(ETextJustify::Center)
		]
	];
	ServerContent->AddSlot().AutoHeight().Padding(2)[ServerButtons];

	TSharedRef<SVerticalBox> TabContent = SNew(SVerticalBox);
	TabContent->AddSlot().AutoHeight().Padding(2)
	[
		MakeExpandableSection(FText::FromString(TEXT("MCP Server")), ServerContent)
	];

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(4)[TabContent];
}

TSharedRef<SWidget> SGKitDevPanel::MakeTabButton(const FText& Label, ETab Tab)
{
	return SNew(SCheckBox)
		.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
		.ToolTipText(FText::Format(FText::FromString(TEXT("Show {0} tools.")), Label))
		.IsChecked_Lambda([this, Tab]() { return GetTabCheckState(Tab); })
		.OnCheckStateChanged_Lambda([this, Tab](const ECheckBoxState NewState) { OnTabCheckStateChanged(NewState, Tab); })
		.Padding(FMargin(8, 4))
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock).Text(Label).Justification(ETextJustify::Center)
		];
}

TSharedRef<SWidget> SGKitDevPanel::MakeExpandableSection(const FText& Title, TSharedRef<SWidget> Content, const bool bInitiallyCollapsed) const
{
	return SNew(SExpandableArea)
		.AreaTitle(Title)
		.AreaTitleFont(FAppStyle::Get().GetFontStyle("NormalFontBold"))
		.BorderImage(FAppStyle::Get().GetBrush("DetailsView.CategoryTop"))
		.HeaderPadding(FMargin(8, 5))
		.Padding(FMargin(8, 6))
		.InitiallyCollapsed(bInitiallyCollapsed)
		.BodyContent()
		[
			Content
		];
}

TSharedRef<SWidget> SGKitDevPanel::MakeActionButton(const FText& Label, const FText& ToolTip, FOnClicked OnClicked) const
{
	return SNew(SButton)
		.OnClicked(OnClicked)
		.HAlign(HAlign_Fill)
		.ContentPadding(FMargin(8, 5))
		.ToolTipText(ToolTip)
		[
			SNew(STextBlock).Text(Label).Justification(ETextJustify::Center).AutoWrapText(true)
		];
}

ECheckBoxState SGKitDevPanel::GetTabCheckState(const ETab Tab) const
{
	return ActiveTab == Tab ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
}

void SGKitDevPanel::OnTabCheckStateChanged(const ECheckBoxState NewState, const ETab Tab)
{
	if (NewState == ECheckBoxState::Checked)
	{
		ActiveTab = Tab;
		if (TabSwitcher.IsValid())
		{
			TabSwitcher->SetActiveWidgetIndex(static_cast<int32>(Tab));
		}
	}
}

UGKitApplicationConfig* SGKitDevPanel::ResolveApplicationConfig() const
{
	if (GEditor)
	{
		if (const FWorldContext* PIEContext = GEditor->GetPIEWorldContext())
		{
			if (UGameInstance* GameInstance = PIEContext->OwningGameInstance)
			{
				if (UGKitApplicationSubsystem* Application = GameInstance->GetSubsystem<UGKitApplicationSubsystem>())
				{
					if (UGKitApplicationConfig* ActiveConfig = Application->GetApplicationConfig())
					{
						return ActiveConfig;
					}
				}
			}
		}
	}

	return UGKitApplicationConfigLibrary::LoadDefaultApplicationConfig();
}

UGKitInputProfile* SGKitDevPanel::ResolveInputProfile() const
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	if (IsValid(Config) && !Config->DefaultInputProfile.IsNull())
	{
		if (UGKitInputProfile* ConfigProfile = Config->DefaultInputProfile.LoadSynchronous())
		{
			return ConfigProfile;
		}
	}

	const UGKitProjectSettings* Settings = GetDefault<UGKitProjectSettings>();
	return Settings && !Settings->DefaultInputProfile.IsNull()
		? Settings->DefaultInputProfile.LoadSynchronous()
		: nullptr;
}

TSharedRef<SWidget> SGKitDevPanel::BuildRouteShortcuts()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	if (!IsValid(Config) || Config->ScreenRegistry.IsNull())
	{
		return SNew(STextBlock).Text(FText::FromString(TEXT("No Screen Registry is assigned in the active Application Config.")));
	}

	UGKitScreenRegistry* Registry = Config->ScreenRegistry.LoadSynchronous();
	if (!IsValid(Registry))
	{
		return SNew(STextBlock).Text(FText::FromString(TEXT("The configured Screen Registry could not be loaded.")));
	}

	TSharedRef<SVerticalBox> RouteButtons = SNew(SVerticalBox);
	int32 AddedRouteCount = 0;
	for (const FGKitScreenRoute& Route : Registry->Routes)
	{
		if (Route.WindowClass.IsNull())
		{
			continue;
		}

		const FString RouteTag = Route.Route.ToString();
		const FText RouteLabel = GetRouteLabel(Route);
		const FText ButtonText = FText::Format(FText::FromString(TEXT("Open {0} Window Blueprint")), RouteLabel);
		const FText ToolTip = FText::Format(
			FText::FromString(TEXT("Open the Widget Blueprint assigned to route {0}.")),
			FText::FromString(Route.Route.ToString()));
		RouteButtons->AddSlot().AutoHeight().Padding(2)
		[
			MakeActionButton(ButtonText, ToolTip, FOnClicked::CreateSP(this, &SGKitDevPanel::OnOpenRouteClicked, RouteTag))
		];
		++AddedRouteCount;
	}

	if (AddedRouteCount == 0)
	{
		RouteButtons->AddSlot().AutoHeight().Padding(4)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("No Window routes with assigned classes.")))
		];
	}

	return RouteButtons;
}

bool SGKitDevPanel::OpenAsset(UObject* Asset, const FText& Description)
{
	if (!IsValid(Asset))
	{
		ReportAction(FText::Format(FText::FromString(TEXT("{0} is not assigned or could not be loaded.")), Description), false);
		return false;
	}

	const FString AssetPath = Asset->GetPathName();
	UAssetEditorSubsystem* AssetEditor = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!AssetEditor || !AssetEditor->OpenEditorForAsset(Asset))
	{
		ReportAction(FText::Format(FText::FromString(TEXT("Could not open {0}: {1}")), Description, FText::FromString(AssetPath)), false);
		return false;
	}

	ReportAction(FText::Format(FText::FromString(TEXT("Opened {0}: {1}")), Description, FText::FromString(AssetPath)), true);
	return true;
}

bool SGKitDevPanel::OpenSoftAsset(const FSoftObjectPath& AssetPath, const FText& Description)
{
	if (AssetPath.IsNull())
	{
		ReportAction(FText::Format(FText::FromString(TEXT("{0} is not assigned.")), Description), false);
		return false;
	}
	return OpenAsset(AssetPath.TryLoad(), Description);
}

bool SGKitDevPanel::OpenBlueprintClass(const FSoftObjectPath& ClassPath, const FText& Description)
{
	if (ClassPath.IsNull())
	{
		ReportAction(FText::Format(FText::FromString(TEXT("{0} is not assigned.")), Description), false);
		return false;
	}

	UClass* WidgetClass = Cast<UClass>(ClassPath.TryLoad());
	UBlueprint* Blueprint = WidgetClass ? Cast<UBlueprint>(WidgetClass->ClassGeneratedBy) : nullptr;
	if (!Blueprint)
	{
		ReportAction(FText::Format(FText::FromString(TEXT("{0} does not refer to an editable Widget Blueprint.")), Description), false);
		return false;
	}
	return OpenAsset(Blueprint, Description);
}

bool SGKitDevPanel::OpenPluginAsset(const FString& RelativeObjectPath, const FText& Description)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("GameKitFramework"));
	if (!Plugin.IsValid())
	{
		ReportAction(FText::FromString(TEXT("GameKitFramework plugin is unavailable.")), false);
		return false;
	}

	FString MountedPath = Plugin->GetMountedAssetPath();
	MountedPath.RemoveFromEnd(TEXT("/"));
	return OpenSoftAsset(FSoftObjectPath(MountedPath / RelativeObjectPath), Description);
}

bool SGKitDevPanel::OpenPluginBlueprint(const FString& RelativeObjectPath, const FText& Description)
{
	return OpenPluginAsset(RelativeObjectPath, Description);
}

void SGKitDevPanel::ReportAction(const FText& Message, const bool bSuccess)
{
	LastActionMessage = Message;
	if (bSuccess)
	{
		UE_LOG(LogGKitDevTools, Display, TEXT("%s"), *Message.ToString());
	}
	else
	{
		UE_LOG(LogGKitDevTools, Warning, TEXT("%s"), *Message.ToString());
	}
}

FReply SGKitDevPanel::OnOpenApplicationConfigClicked()
{
	OpenAsset(ResolveApplicationConfig(), FText::FromString(TEXT("Application Config")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenScreenRegistryClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenSoftAsset(Config ? Config->ScreenRegistry.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Screen Registry")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenFrontendMapClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenSoftAsset(Config ? Config->FrontendMap.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Frontend Map")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenLoadingMapClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenSoftAsset(Config ? Config->LoadingMap.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Loading Map")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenDefaultGameMapClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenSoftAsset(Config ? Config->DefaultGameMap.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Default Gameplay Map")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenFrontendRootClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenBlueprintClass(Config ? Config->FrontendUIRootClass.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Application UI Root")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenGameRootClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenBlueprintClass(Config ? Config->GameUIRootClass.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Game UI Root")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenTransitionOverlayClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenBlueprintClass(Config ? Config->TransitionOverlayClass.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Transition Overlay")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenLoadingPresentationClicked()
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	OpenBlueprintClass(Config ? Config->LoadingPresentationClass.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Loading Presentation")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenRouteClicked(FString RouteTag)
{
	UGKitApplicationConfig* Config = ResolveApplicationConfig();
	UGKitScreenRegistry* Registry = Config && !Config->ScreenRegistry.IsNull()
		? Config->ScreenRegistry.LoadSynchronous()
		: nullptr;
	const FGameplayTag RouteGameplayTag = FGameplayTag::RequestGameplayTag(FName(*RouteTag), false);
	FGKitScreenRoute Route;
	if (!Registry || !Registry->FindRoute(RouteGameplayTag, Route))
	{
		ReportAction(FText::Format(FText::FromString(TEXT("Route {0} is no longer present in the active Screen Registry.")), FText::FromString(RouteTag)), false);
		return FReply::Handled();
	}

	OpenBlueprintClass(Route.WindowClass.ToSoftObjectPath(), FText::Format(FText::FromString(TEXT("Window Blueprint: {0}")), GetRouteLabel(Route)));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenProjectSettingsClicked()
{
	ISettingsModule* Settings = FModuleManager::LoadModulePtr<ISettingsModule>(TEXT("Settings"));
	if (!Settings)
	{
		ReportAction(FText::FromString(TEXT("Project Settings module is unavailable.")), false);
		return FReply::Handled();
	}

	const UGKitProjectSettings* ProjectSettings = GetDefault<UGKitProjectSettings>();
	Settings->ShowViewer(TEXT("Project"), ProjectSettings->GetCategoryName(), ProjectSettings->GetSectionName());
	ReportAction(FText::FromString(TEXT("Opened GameKit Framework Project Settings.")), true);
	return FReply::Handled();
}

FReply SGKitDevPanel::OnCreatePluginMapTemplatesClicked()
{
	const FText Report = UGKitProjectMapTemplateLibrary::CreatePluginMapTemplates();
	ReportAction(Report, !Report.ToString().StartsWith(TEXT("Error:")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnInitializeProjectApplicationConfigClicked()
{
	const FText Report = UGKitProjectMapTemplateLibrary::InitializeProjectApplicationConfig();
	ReportAction(Report, !Report.ToString().StartsWith(TEXT("Error:")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenProjectRenderingSettingsClicked()
{
	ISettingsModule* Settings = FModuleManager::LoadModulePtr<ISettingsModule>(TEXT("Settings"));
	if (!Settings)
	{
		ReportAction(FText::FromString(TEXT("Project Settings module is unavailable.")), false);
		return FReply::Handled();
	}

	Settings->ShowViewer(TEXT("Project"), TEXT("Engine"), TEXT("Rendering"));
	ReportAction(FText::FromString(TEXT("Opened Project Settings -> Engine -> Rendering.")), true);
	return FReply::Handled();
}

FReply SGKitDevPanel::OnApplyRenderingBaselineClicked()
{
	const FGKitRenderingBaselineResult Result = FGKitRenderingBaseline::Apply();
	ReportAction(FText::FromString(Result.Message), Result.bSucceeded);
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenDefaultLightingPresetClicked()
{
	OpenPluginAsset(
		TEXT("Environment/Lighting/DA_GKitLighting_Default.DA_GKitLighting_Default"),
		FText::FromString(TEXT("GKit Default Lighting Preset")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnRefreshLightingClicked()
{
	RefreshLightingRows();
	LightingReportStatusMessage = FText::FromString(TEXT("Loaded lighting Actors rescanned."));
	RefreshLightingReport();
	return FReply::Handled();
}

FReply SGKitDevPanel::OnCheckLightingSettingsClicked(const EGKitLightingType Type)
{
	const FGKitLightingOperationResult Result = FGKitLightingEditorTools::CheckSelected(Type);
	if (Result.bSucceeded)
	{
		LightingCheckReport = Result;
		LightingReportTarget = FGKitLightingEditorTools::GetActorStatus(Type).TargetActor;
		bHasLightingCheckReport = true;
		LightingReportStatusMessage = Result.Message;
	}
	else
	{
		ClearLightingReport(Result.Message);
	}
	RefreshLightingReport();
	return FReply::Handled();
}

FReply SGKitDevPanel::OnSetupLightingSettingsClicked(const EGKitLightingType Type)
{
	const FGKitLightingOperationResult Result = FGKitLightingEditorTools::SetupSelected(Type);
	ClearLightingReport(Result.Message);
	RefreshLightingRows(false);
	return FReply::Handled();
}

FReply SGKitDevPanel::OnCreateLightingActorClicked(const EGKitLightingType Type)
{
	const FGKitLightingOperationResult Result = FGKitLightingEditorTools::CreateActor(Type);
	ClearLightingReport(Result.Message);
	RefreshLightingRows(false);
	return FReply::Handled();
}

FReply SGKitDevPanel::OnSelectLightingActorClicked(const EGKitLightingType Type)
{
	const FGKitLightingActorStatus Status = FGKitLightingEditorTools::GetActorStatus(Type);
	AActor* Target = Status.TargetActor.Get();
	if (!Target && Status.Candidates.Num() == 1)
	{
		Target = Status.Candidates[0].Get();
	}
	if (Target && FGKitLightingEditorTools::SelectActor(Type, Target))
	{
		RefreshLightingRows();
		LightingReportStatusMessage = FText::Format(FText::FromString(TEXT("Selected and focused {0}.")), FText::FromString(Target->GetActorLabel()));
		RefreshLightingReport();
	}
	else
	{
		LightingReportStatusMessage = Status.StatusText;
		RefreshLightingReport();
	}
	return FReply::Handled();
}

FReply SGKitDevPanel::OnSelectSpecificLightingActorClicked(const EGKitLightingType Type, const TWeakObjectPtr<AActor> Actor)
{
	if (Actor.IsValid() && FGKitLightingEditorTools::SelectActor(Type, Actor.Get()))
	{
		RefreshLightingRows();
		LightingReportStatusMessage = FText::Format(FText::FromString(TEXT("Selected and focused {0}.")), FText::FromString(Actor->GetActorLabel()));
		RefreshLightingReport();
	}
	else
	{
		LightingReportStatusMessage = FText::FromString(TEXT("The selected lighting Actor is no longer available."));
		RefreshLightingReport();
	}
	return FReply::Handled();
}

void SGKitDevPanel::OnShowAllLightingPropertiesChanged(const ECheckBoxState NewState)
{
	bShowAllLightingProperties = NewState == ECheckBoxState::Checked;
	RefreshLightingReport();
}

void SGKitDevPanel::RefreshLightingRows(const bool bClearReportIfTargetChanged)
{
	static const EGKitLightingType LightingTypes[] =
	{
		EGKitLightingType::DirectionalLight,
		EGKitLightingType::SkyLight,
		EGKitLightingType::SkyAtmosphere,
		EGKitLightingType::HeightFog,
		EGKitLightingType::PostProcess
	};

	for (const EGKitLightingType Type : LightingTypes)
	{
		LightingStatuses.Add(Type, FGKitLightingEditorTools::GetActorStatus(Type));
	}

	if (bClearReportIfTargetChanged && bHasLightingCheckReport)
	{
		const FGKitLightingActorStatus* CurrentStatus = LightingStatuses.Find(LightingCheckReport.Type);
		const TWeakObjectPtr<AActor> CurrentTarget = CurrentStatus ? CurrentStatus->TargetActor : TWeakObjectPtr<AActor>();
		if (!LightingReportTarget.IsValid() || CurrentTarget != LightingReportTarget)
		{
			ClearLightingReport(NSLOCTEXT("GKitDevTools", "LightingReportStale", "Check report cleared because the resolved Actor changed."));
		}
	}

	if (LightingRowsBox.IsValid())
	{
		LightingRowsBox->ClearChildren();
		for (const EGKitLightingType Type : LightingTypes)
		{
			LightingRowsBox->AddSlot().AutoHeight().Padding(FMargin(1, 1))
			[
				BuildLightingActorRow(Type)
			];
		}
	}

	RefreshLightingReport();
	Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
}

void SGKitDevPanel::RefreshLightingReport()
{
	if (!LightingReportBox.IsValid())
	{
		return;
	}

	LightingReportBox->ClearChildren();
	if (!bHasLightingCheckReport)
	{
		LightingReportBox->AddSlot().AutoHeight().Padding(FMargin(4, 2))
		[
			SNew(STextBlock)
			.Text(LightingReportStatusMessage)
			.AutoWrapText(true)
			.Font(FAppStyle::Get().GetFontStyle("SmallFont"))
		];
		return;
	}

	const FText TypeName = [&]()
	{
		switch (LightingCheckReport.Type)
		{
		case EGKitLightingType::DirectionalLight: return FText::FromString(TEXT("Directional Light"));
		case EGKitLightingType::SkyLight: return FText::FromString(TEXT("SkyLight"));
		case EGKitLightingType::SkyAtmosphere: return FText::FromString(TEXT("Sky Atmosphere"));
		case EGKitLightingType::HeightFog: return FText::FromString(TEXT("Exponential Height Fog"));
		case EGKitLightingType::PostProcess: return FText::FromString(TEXT("Post Process"));
		default: return FText::FromString(TEXT("Lighting"));
		}
	}();
	const FText Summary = FText::Format(
		FText::FromString(TEXT("{0} | {1} | {2} matching, {3} different")),
		FText::FromString(LightingCheckReport.TargetActorLabel),
		TypeName,
		FText::AsNumber(LightingCheckReport.MatchCount),
		FText::AsNumber(LightingCheckReport.DifferenceCount));
	LightingReportBox->AddSlot().AutoHeight().Padding(FMargin(4, 2))
	[
		SNew(STextBlock)
		.Text(Summary)
		.Font(FAppStyle::Get().GetFontStyle("SmallBoldFont"))
		.ToolTipText(FText::Format(FText::FromString(TEXT("Actor: {0}\nType: {1}")),
			FText::FromString(LightingCheckReport.TargetActorLabel), TypeName))
	];
	LightingReportBox->AddSlot().AutoHeight().Padding(FMargin(4, 2))
	[
		SNew(SCheckBox)
		.IsChecked(bShowAllLightingProperties ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
		.OnCheckStateChanged(this, &SGKitDevPanel::OnShowAllLightingPropertiesChanged)
		.ToolTipText(FText::FromString(TEXT("Show matching properties as well as differences.")))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Show All Properties"))).Font(FAppStyle::Get().GetFontStyle("SmallFont"))
		]
	];

	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
	AddLightingReportCell(Header, FText::FromString(TEXT("Property")), 0.32f, FText::FromString(TEXT("Property compared with the Lighting Preset.")));
	AddLightingReportCell(Header, FText::FromString(TEXT("Current")), 0.34f, FText::FromString(TEXT("Current value on the target Actor/component.")));
	AddLightingReportCell(Header, FText::FromString(TEXT("Expected")), 0.34f, FText::FromString(TEXT("Expected value from DA_GKitLighting_Default.")));
	Table->AddSlot().AutoHeight().Padding(FMargin(2, 1))[Header];

	for (const FGKitLightingPropertyValue& Property : LightingCheckReport.Properties)
	{
		if (Property.bMatches && !bShowAllLightingProperties)
		{
			continue;
		}

		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		AddLightingReportCell(Row, FText::FromString(Property.Property), 0.32f, FText::FromString(Property.Property), !Property.bMatches);
		AddLightingReportCell(Row, FText::FromString(Property.Current), 0.34f, FText::FromString(Property.CurrentTooltip.IsEmpty() ? Property.Current : Property.CurrentTooltip), !Property.bMatches);
		AddLightingReportCell(Row, FText::FromString(Property.Expected), 0.34f, FText::FromString(Property.ExpectedTooltip.IsEmpty() ? Property.Expected : Property.ExpectedTooltip), !Property.bMatches);
		Table->AddSlot().AutoHeight().Padding(FMargin(2, 1))[Row];
	}

	LightingReportBox->AddSlot().AutoHeight().Padding(FMargin(2, 2))
	[
		SNew(SBox)
		.MaxDesiredHeight(220.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()[Table]
		]
	];
}

void SGKitDevPanel::ClearLightingReport(const FText& StatusMessage)
{
	bHasLightingCheckReport = false;
	LightingCheckReport = FGKitLightingOperationResult();
	LightingReportTarget.Reset();
	LightingReportStatusMessage = StatusMessage;
	RefreshLightingReport();
}

FText SGKitDevPanel::GetLightingStatusText(const EGKitLightingType Type) const
{
	if (const FGKitLightingActorStatus* Status = LightingStatuses.Find(Type))
	{
		FString StatusText = Status->StatusText.ToString();
		if (!Status->TargetLabel.IsEmpty())
		{
			StatusText += TEXT(" | ");
			StatusText += Status->TargetLabel.ToString();
		}
		else if (Status->Candidates.Num() > 1)
		{
			TArray<FString> CandidateLabels;
			for (const TWeakObjectPtr<AActor>& Candidate : Status->Candidates)
			{
				if (const AActor* Actor = Candidate.Get())
				{
					CandidateLabels.Add(Actor->GetActorLabel());
				}
			}
			if (!CandidateLabels.IsEmpty())
			{
				StatusText += TEXT(" | ");
				StatusText += FString::Join(CandidateLabels, TEXT(", "));
			}
		}
		return FText::FromString(StatusText);
	}
	return NSLOCTEXT("GKitDevTools", "LightingStatusUnavailable", "Not Found");
}

FText SGKitDevPanel::GetLightingActorNameText(const EGKitLightingType Type) const
{
	if (const FGKitLightingActorStatus* Status = LightingStatuses.Find(Type))
	{
		if (AActor* Target = Status->TargetActor.Get())
		{
			return FText::FromString(FString::Printf(TEXT("Actor: %s\nPath: %s"), *Target->GetActorLabel(), *Target->GetPathName()));
		}

		TArray<FString> Labels;
		for (const TWeakObjectPtr<AActor>& Candidate : Status->Candidates)
		{
			if (AActor* Actor = Candidate.Get())
			{
				Labels.Add(Actor->GetActorLabel());
			}
		}
		if (!Labels.IsEmpty())
		{
			return FText::FromString(FString::Join(Labels, TEXT(" · ")));
		}
	}
	return FText::GetEmpty();
}

void SGKitDevPanel::AddLightingReportCell(TSharedRef<SHorizontalBox> Row, const FText& Value, const float Width, const FText& ToolTip, const bool bDifferent) const
{
	Row->AddSlot().FillWidth(Width).Padding(FMargin(3, 1))
	[
		SNew(STextBlock)
		.Text(Value)
		.ToolTipText(ToolTip)
		.AutoWrapText(false)
		.Clipping(EWidgetClipping::ClipToBounds)
		.Font(FAppStyle::Get().GetFontStyle("SmallFont"))
		.ColorAndOpacity(bDifferent ? FSlateColor(FLinearColor(0.92f, 0.68f, 0.36f, 1.0f)) : FSlateColor::UseForeground())
	];
}

void SGKitDevPanel::OnEditorSelectionChanged(UObject* /*NewSelection*/)
{
	ScheduleLightingRefresh();
}

void SGKitDevPanel::OnLevelActorListChanged()
{
	ScheduleLightingRefresh();
}

void SGKitDevPanel::OnLevelActorAdded(AActor* /*Actor*/)
{
	ScheduleLightingRefresh();
}

void SGKitDevPanel::OnLevelActorDeleted(AActor* /*Actor*/)
{
	ScheduleLightingRefresh();
}

void SGKitDevPanel::OnMapOpened(const FString& /*Filename*/, const bool /*bAsTemplate*/)
{
	ClearLightingReport(NSLOCTEXT("GKitDevTools", "LightingMapOpened", "Level changed. Run Check to compare the lighting preset."));
	ScheduleLightingRefresh();
}

void SGKitDevPanel::ScheduleLightingRefresh()
{
	if (bLightingRefreshQueued)
	{
		return;
	}

	bLightingRefreshQueued = true;
	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateSP(this, &SGKitDevPanel::HandleDeferredLightingRefresh),
		0.0f);
}

bool SGKitDevPanel::HandleDeferredLightingRefresh(float /*DeltaTime*/)
{
	bLightingRefreshQueued = false;
	RefreshLightingRows();
	return false;
}

FReply SGKitDevPanel::OnOpenInputProfileClicked()
{
	OpenAsset(ResolveInputProfile(), FText::FromString(TEXT("Default Input Profile")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenPlayerControllerBlueprintClicked()
{
	OpenPluginBlueprint(
		TEXT("Blueprints/Player/BP_GKitPlayerController.BP_GKitPlayerController"),
		FText::FromString(TEXT("GKit PlayerController Blueprint")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenCharacterBlueprintClicked()
{
	OpenPluginBlueprint(
		TEXT("Blueprints/Player/BP_GKitCharacter.BP_GKitCharacter"),
		FText::FromString(TEXT("GKit Character Blueprint")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenGameModeBlueprintClicked()
{
	OpenPluginBlueprint(
		TEXT("Blueprints/GameMode/BP_GKitGameMode.BP_GKitGameMode"),
		FText::FromString(TEXT("GKit GameMode Blueprint")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenGameplayMappingContextClicked()
{
	UGKitInputProfile* Profile = ResolveInputProfile();
	OpenSoftAsset(Profile ? Profile->GameplayMappingContext.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Gameplay Mapping Context")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenUIMappingContextClicked()
{
	UGKitInputProfile* Profile = ResolveInputProfile();
	OpenSoftAsset(Profile ? Profile->UIMappingContext.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("UI Mapping Context")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenLoadingMappingContextClicked()
{
	UGKitInputProfile* Profile = ResolveInputProfile();
	OpenSoftAsset(Profile ? Profile->LoadingMappingContext.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Loading Mapping Context")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenInspectMappingContextClicked()
{
	UGKitInputProfile* Profile = ResolveInputProfile();
	OpenSoftAsset(Profile ? Profile->InspectMappingContext.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Inspect Mapping Context")));
	return FReply::Handled();
}

FReply SGKitDevPanel::OnOpenCommonInputDataClicked()
{
	UGKitInputProfile* Profile = ResolveInputProfile();
	OpenBlueprintClass(Profile ? Profile->CommonInputDataClass.ToSoftObjectPath() : FSoftObjectPath(), FText::FromString(TEXT("Common Input Data")));
	return FReply::Handled();
}

FText SGKitDevPanel::GetMCPStatusText() const
{
#if WITH_GKIT_MCP
	if (!IPluginManager::Get().FindPlugin(TEXT("ModelContextProtocol")))
	{
		return FText::FromString(TEXT("Status: Unreal MCP plugin is not installed."));
	}
	if (!IsMCPPluginEnabled())
	{
		return FText::FromString(TEXT("Status: Unreal MCP plugin is installed but disabled."));
	}
	const FModelContextProtocolServer* Server = GetMCPServer();
	if (!Server)
	{
		return FText::FromString(TEXT("Status: MCP module is available; server is stopped."));
	}
	return FText::FromString(FString::Printf(TEXT("Status: %s"), Server->IsServerRunning() ? TEXT("Running") : TEXT("Stopped")));
#else
	return FText::FromString(TEXT("Status: Unreal MCP is not enabled for this project build."));
#endif
}

FText SGKitDevPanel::GetMCPPortText() const
{
#if WITH_GKIT_MCP
	if (!IPluginManager::Get().FindPlugin(TEXT("ModelContextProtocol")) || !IsMCPPluginEnabled())
	{
		return FText::FromString(TEXT("Port: unavailable"));
	}
	if (const FModelContextProtocolServer* Server = GetMCPServer(); Server && Server->IsServerRunning())
	{
		return FText::FromString(FString::Printf(TEXT("Port: %u (active)"), Server->GetServerPort()));
	}
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("ModelContextProtocolEngine")))
	{
		return FText::FromString(TEXT("Port: MCP settings module is not loaded"));
	}
	return FText::FromString(FString::Printf(TEXT("Port: %u (configured)"), UE::ModelContextProtocol::GetServerPortNumber()));
#else
	return FText::FromString(TEXT("Port: unavailable"));
#endif
}

bool SGKitDevPanel::CanStartMCP() const
{
#if WITH_GKIT_MCP
	if (!IsMCPPluginEnabled())
	{
		return false;
	}
	const FModelContextProtocolServer* Server = GetMCPServer();
	return !Server || !Server->IsServerRunning();
#else
	return false;
#endif
}

bool SGKitDevPanel::CanStopMCP() const
{
#if WITH_GKIT_MCP
	const FModelContextProtocolServer* Server = GetMCPServer();
	return IsMCPPluginEnabled() && Server && Server->IsServerRunning();
#else
	return false;
#endif
}

FReply SGKitDevPanel::OnStartMCPClicked()
{
#if WITH_GKIT_MCP
	if (!IsMCPPluginEnabled())
	{
		ReportAction(FText::FromString(TEXT("Enable Unreal MCP in Edit > Plugins before starting its server.")), false);
		return FReply::Handled();
	}

	IModelContextProtocolModule* MCP = GetLoadedMCPModule();
	if (!MCP)
	{
		MCP = FModuleManager::Get().LoadModulePtr<IModelContextProtocolModule>(TEXT("ModelContextProtocol"));
	}
	if (!MCP)
	{
		ReportAction(FText::FromString(TEXT("Unreal MCP module could not be loaded.")), false);
		return FReply::Handled();
	}

	if (FModelContextProtocolServer* ExistingServer = MCP->GetServer(); ExistingServer && ExistingServer->IsServerRunning())
	{
		ReportAction(FText::FromString(TEXT("Unreal MCP server is already running; no second server was started.")), true);
		return FReply::Handled();
	}

	const uint32 Port = UE::ModelContextProtocol::GetServerPortNumber();
	const FString UrlPath = UE::ModelContextProtocol::GetServerUrlPath();
	MCP->StartServer(Port, UrlPath);
	const FModelContextProtocolServer* Server = MCP->GetServer();
	ReportAction(Server && Server->IsServerRunning()
		? FText::Format(FText::FromString(TEXT("Unreal MCP server is running on port {0}.")), FText::AsNumber(Server->GetServerPort()))
		: FText::FromString(TEXT("Unreal MCP server start was not confirmed.")), Server && Server->IsServerRunning());
#else
	ReportAction(FText::FromString(TEXT("Unreal MCP is not available in this project build.")), false);
#endif
	return FReply::Handled();
}

FReply SGKitDevPanel::OnStopMCPClicked()
{
#if WITH_GKIT_MCP
	if (IModelContextProtocolModule* MCP = GetLoadedMCPModule())
	{
		const FModelContextProtocolServer* Server = MCP->GetServer();
		if (Server && Server->IsServerRunning())
		{
			MCP->StopServer();
			const FModelContextProtocolServer* StoppedServer = MCP->GetServer();
			ReportAction(!StoppedServer || !StoppedServer->IsServerRunning()
				? FText::FromString(TEXT("Unreal MCP server stopped."))
				: FText::FromString(TEXT("Unreal MCP server stop was not confirmed.")), !StoppedServer || !StoppedServer->IsServerRunning());
			return FReply::Handled();
		}
	}
	ReportAction(FText::FromString(TEXT("Unreal MCP server is not running.")), false);
#else
	ReportAction(FText::FromString(TEXT("Unreal MCP is not available in this project build.")), false);
#endif
	return FReply::Handled();
}
