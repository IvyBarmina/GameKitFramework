#include "ProjectInitialization/GKitProjectMapTemplateLibrary.h"

#include "AssetToolsModule.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/LevelScriptActor.h"
#include "Engine/LevelScriptBlueprint.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "FileHelpers.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Application/Configuration/GKitProjectSettings.h"
#include "Application/Configuration/GKitApplicationConfig.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_GetSubsystem.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "Subsystems/EditorAssetSubsystem.h"
#include "Lighting/GKitLightingEditorTools.h"
#include "Application/Composition/GKitApplicationSubsystem.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "IAssetTools.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace
{
	constexpr TCHAR FrontendSource[] = TEXT("/Game/CorporateGraveyard/Maps/L_Main.L_Main");
	constexpr TCHAR LoadingSource[] = TEXT("/Game/CorporateGraveyard/Maps/L_Loading.L_Loading");
	constexpr TCHAR GameplaySource[] = TEXT("/Game/CorporateGraveyard/Maps/L_MigrationProof.L_MigrationProof");
	constexpr TCHAR TemplateFolder[] = TEXT("/GameKitFramework/Templates/Maps");
	constexpr TCHAR GameModePath[] = TEXT("/GameKitFramework/Blueprints/GameMode/BP_GKitGameMode.BP_GKitGameMode");
	constexpr TCHAR FrontendModePath[] = TEXT("/GameKitFramework/Blueprints/GameMode/BP_GKitFrontendGameMode.BP_GKitFrontendGameMode");
	constexpr TCHAR LoadingModePath[] = TEXT("/GameKitFramework/Blueprints/GameMode/BP_GKitLoadingGameMode.BP_GKitLoadingGameMode");
	constexpr TCHAR PlayerControllerPath[] = TEXT("/GameKitFramework/Blueprints/Player/BP_GKitPlayerController.BP_GKitPlayerController_C");
	constexpr TCHAR DefaultConfigPath[] = TEXT("/GameKitFramework/Data/Configuration/DA_GKAppConfig.DA_GKAppConfig");
	constexpr TCHAR ProjectConfigName[] = TEXT("DA_GKitApplicationConfig");
	const FName WorldRoleVariableName(TEXT("WorldRole"));

	struct FMapTemplateSource
	{
		const TCHAR* Name;
		const TCHAR* Source;
		const TCHAR* Mode;
		bool bNeedsPlayerStart;
		bool bNeedsCamera;
		float CameraFov;
		bool bNeedsLighting;
	};

	const FMapTemplateSource MapTemplateSources[] = {
		{TEXT("L_GKitFrontend"), FrontendSource, FrontendModePath, false, true, 35.0f, false},
		{TEXT("L_GKitLoading"), LoadingSource, LoadingModePath, false, true, 45.0f, false},
		{TEXT("L_GKitGameplay"), GameplaySource, GameModePath, true, false, 0.0f, true}
	};

	struct FGKitMapTemplateJob
	{
		FString OriginalFilename;
		int32 NextMapIndex = 0;
		TArray<FString> Results;
		TArray<FString> CreatedTemplatePaths;
		FString FailedTemplatePath;
		FText Failure;
		bool bRestoreOriginal = false;
	};

	TSharedPtr<FGKitMapTemplateJob> ActiveMapTemplateJob;
	FDelegateHandle MapTemplatePostTickHandle;

	FString ObjectPathToPackage(const FString& ObjectPath)
	{
		return FPackageName::ObjectPathToPackageName(ObjectPath);
	}

	bool AssetExists(const FString& ObjectPath)
	{
		return FPackageName::DoesPackageExist(ObjectPathToPackage(ObjectPath));
	}

	bool SaveAssetObject(UObject* Asset)
	{
		if (!IsValid(Asset))
		{
			return false;
		}

		if (!GEditor)
		{
			return false;
		}

		UEditorAssetSubsystem* AssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
		return AssetSubsystem && AssetSubsystem->SaveLoadedAsset(Asset, false);
	}

	UBlueprint* LoadBlueprint(const TCHAR* ObjectPath)
	{
		return LoadObject<UBlueprint>(nullptr, ObjectPath);
	}

	bool SetBlueprintRoleDefault(UBlueprint* Blueprint, const EGKitWorldRole Role, const bool bNoPawn, FText& OutError)
	{
		if (!Blueprint || !Blueprint->GeneratedClass)
		{
			OutError = FText::FromString(TEXT("The GameMode Blueprint has no generated class."));
			return false;
		}

		AGameModeBase* GameMode = Cast<AGameModeBase>(Blueprint->GeneratedClass->GetDefaultObject());
		if (!GameMode)
		{
			OutError = FText::FromString(TEXT("The GameMode Blueprint generated class is not an AGameModeBase."));
			return false;
		}

		FProperty* RoleProperty = GameMode->GetClass()->FindPropertyByName(WorldRoleVariableName);
		FNumericProperty* NumericRoleProperty = nullptr;
		if (FEnumProperty* EnumRoleProperty = CastField<FEnumProperty>(RoleProperty))
		{
			NumericRoleProperty = CastField<FNumericProperty>(EnumRoleProperty->GetUnderlyingProperty());
		}
		else
		{
			NumericRoleProperty = CastField<FNumericProperty>(RoleProperty);
		}
		if (!RoleProperty || !NumericRoleProperty)
		{
			const FString PropertyType = RoleProperty ? RoleProperty->GetClass()->GetName() : TEXT("missing");
			OutError = FText::FromString(FString::Printf(TEXT("WorldRole must be a reflected numeric/enum property on the GameMode CDO (found %s)."), *PropertyType));
			return false;
		}

		NumericRoleProperty->SetIntPropertyValue(RoleProperty->ContainerPtrToValuePtr<void>(GameMode), static_cast<int64>(Role));
		if (bNoPawn)
		{
			GameMode->DefaultPawnClass = nullptr;
		}

		if (UBlueprintGeneratedClass* GeneratedClass = Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass))
		{
			if (AGameModeBase* MutableCDO = Cast<AGameModeBase>(GeneratedClass->GetDefaultObject()))
			{
				UClass* GKitPlayerControllerClass = LoadClass<APlayerController>(nullptr, PlayerControllerPath);
				if (!GKitPlayerControllerClass)
				{
					OutError = FText::FromString(TEXT("BP_GKitPlayerController could not be loaded for the GameMode default."));
					return false;
				}
				MutableCDO->PlayerControllerClass = GKitPlayerControllerClass;
				MutableCDO->DefaultPawnClass = bNoPawn ? nullptr : MutableCDO->DefaultPawnClass;
				MutableCDO->MarkPackageDirty();
			}
		}

		Blueprint->MarkPackageDirty();
		if (!SaveAssetObject(Blueprint))
		{
			OutError = FText::Format(FText::FromString(TEXT("Could not save GameMode Blueprint {0}.")), FText::FromString(Blueprint->GetPathName()));
			return false;
		}
		return true;
	}

	bool EnsureRoleAwareGameModes(FText& OutError)
	{
		UBlueprint* BaseBlueprint = LoadBlueprint(GameModePath);
		if (!BaseBlueprint || !BaseBlueprint->GeneratedClass)
		{
			OutError = FText::FromString(TEXT("BP_GKitGameMode is unavailable."));
			return false;
		}

		if (FBlueprintEditorUtils::FindNewVariableIndex(BaseBlueprint, WorldRoleVariableName) == INDEX_NONE)
		{
			FEdGraphPinType RolePinType;
			RolePinType.PinCategory = UEdGraphSchema_K2::PC_Byte;
			RolePinType.PinSubCategoryObject = StaticEnum<EGKitWorldRole>();
			if (!FBlueprintEditorUtils::AddMemberVariable(BaseBlueprint, WorldRoleVariableName, RolePinType, TEXT("Gameplay")))
			{
				OutError = FText::FromString(TEXT("Could not add the editable WorldRole default to BP_GKitGameMode."));
				return false;
			}
		}

		UEdGraph* EventGraph = FBlueprintEditorUtils::FindEventGraph(BaseBlueprint);
		if (!EventGraph)
		{
			OutError = FText::FromString(TEXT("BP_GKitGameMode has no EventGraph."));
			return false;
		}

		UK2Node_CallFunction* RegisterNode = nullptr;
		for (UEdGraphNode* Node : EventGraph->Nodes)
		{
			if (UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node))
			{
				if (CallNode->FunctionReference.GetMemberName() == GET_FUNCTION_NAME_CHECKED(UGKitApplicationSubsystem, RegisterWorldRole))
				{
					RegisterNode = CallNode;
					break;
				}
			}
		}
		if (!RegisterNode)
		{
			OutError = FText::FromString(TEXT("BP_GKitGameMode does not call UGKitApplicationSubsystem::RegisterWorldRole."));
			return false;
		}

		UEdGraphPin* RolePin = RegisterNode->FindPin(TEXT("Role"));
		if (!RolePin)
		{
			OutError = FText::FromString(TEXT("RegisterWorldRole node has no Role pin."));
			return false;
		}

		if (RolePin->LinkedTo.IsEmpty())
		{
			UK2Node_VariableGet* RoleGetter = nullptr;
			for (UEdGraphNode* Node : EventGraph->Nodes)
			{
				if (UK2Node_VariableGet* VariableGet = Cast<UK2Node_VariableGet>(Node))
				{
					if (VariableGet->VariableReference.GetMemberName() == WorldRoleVariableName)
					{
						RoleGetter = VariableGet;
						break;
					}
				}
			}
			if (!RoleGetter)
			{
				RoleGetter = NewObject<UK2Node_VariableGet>(EventGraph);
				RoleGetter->VariableReference.SetSelfMember(WorldRoleVariableName);
				EventGraph->AddNode(RoleGetter, true, false);
				RoleGetter->CreateNewGuid();
				RoleGetter->PostPlacedNewNode();
				RoleGetter->AllocateDefaultPins();
				RoleGetter->NodePosX = 620;
				RoleGetter->NodePosY = 220;
			}

			UEdGraphPin* GetterPin = RoleGetter->FindPin(WorldRoleVariableName);
			if (!GetterPin || !GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(GetterPin, RolePin))
			{
				OutError = FText::FromString(TEXT("Could not connect the editable WorldRole value to RegisterWorldRole."));
				return false;
			}
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BaseBlueprint);
		FKismetEditorUtilities::CompileBlueprint(BaseBlueprint);
		if (!SetBlueprintRoleDefault(BaseBlueprint, EGKitWorldRole::Gameplay, false, OutError))
		{
			return false;
		}

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		const FString BaseFolder = FPackageName::GetLongPackagePath(ObjectPathToPackage(GameModePath));
		UBlueprint* FrontendBlueprint = LoadBlueprint(FrontendModePath);
		if (!FrontendBlueprint)
		{
			FrontendBlueprint = Cast<UBlueprint>(AssetTools.DuplicateAsset(TEXT("BP_GKitFrontendGameMode"), BaseFolder, BaseBlueprint));
		}
		UBlueprint* LoadingBlueprint = LoadBlueprint(LoadingModePath);
		if (!LoadingBlueprint)
		{
			LoadingBlueprint = Cast<UBlueprint>(AssetTools.DuplicateAsset(TEXT("BP_GKitLoadingGameMode"), BaseFolder, BaseBlueprint));
		}
		if (!FrontendBlueprint || !LoadingBlueprint)
		{
			OutError = FText::FromString(TEXT("Could not create the Frontend and Loading GameMode Blueprint variants."));
			return false;
		}

	FKismetEditorUtilities::CompileBlueprint(FrontendBlueprint);
	FKismetEditorUtilities::CompileBlueprint(LoadingBlueprint);
		if (!SetBlueprintRoleDefault(FrontendBlueprint, EGKitWorldRole::Frontend, true, OutError)
			|| !SetBlueprintRoleDefault(LoadingBlueprint, EGKitWorldRole::Loading, true, OutError))
		{
			return false;
		}
		return true;
	}

	void ClearLevelScript(ULevel* Level)
	{
		if (!Level)
		{
			return;
		}

		ULevelScriptBlueprint* LevelBlueprint = Level->GetLevelScriptBlueprint(true);
		if (!LevelBlueprint)
		{
			return;
		}

		TArray<UEdGraph*> Graphs;
		LevelBlueprint->GetAllGraphs(Graphs);
		for (UEdGraph* Graph : Graphs)
		{
			if (!Graph)
			{
				continue;
			}
			const TArray<UEdGraphNode*> Nodes = Graph->Nodes;
			for (UEdGraphNode* Node : Nodes)
			{
				Graph->RemoveNode(Node);
			}
		}

		TArray<FName> VariableNames;
		for (const FBPVariableDescription& Variable : LevelBlueprint->NewVariables)
		{
			VariableNames.Add(Variable.VarName);
		}
		for (const FName& VariableName : VariableNames)
		{
			FBlueprintEditorUtils::RemoveMemberVariable(LevelBlueprint, VariableName);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(LevelBlueprint);
		FKismetEditorUtilities::CompileBlueprint(LevelBlueprint);
		LevelBlueprint->MarkPackageDirty();
	}

	bool ConfigureLoadedTemplateMap(const FMapTemplateSource& Template, FText& OutError)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World || !World->PersistentLevel)
		{
			OutError = FText::FromString(TEXT("The opened template has no Editor World."));
			return false;
		}

		FTransform StartTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 100.0));
		bool bFoundStart = false;
		FTransform CameraTransform(FRotator::ZeroRotator, FVector::ZeroVector);
		bool bFoundCamera = false;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (APlayerStart* PlayerStart = Cast<APlayerStart>(Actor))
			{
				if (!bFoundStart)
				{
					StartTransform = PlayerStart->GetActorTransform();
					bFoundStart = true;
				}
			}

			if (!bFoundCamera)
			{
				if (Cast<ACameraActor>(Actor) || Actor->GetActorLabel().Contains(TEXT("Camera"), ESearchCase::IgnoreCase)
					|| Actor->GetClass()->GetName().Contains(TEXT("Camera"), ESearchCase::IgnoreCase))
				{
					CameraTransform = Actor->GetActorTransform();
					bFoundCamera = true;
				}
			}
		}

		TArray<AActor*> ActorsToRemove;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!Actor || Cast<AWorldSettings>(Actor) || Cast<ALevelScriptActor>(Actor))
			{
				continue;
			}
			ActorsToRemove.Add(Actor);
		}
		for (AActor* Actor : ActorsToRemove)
		{
			World->EditorDestroyActor(Actor, true);
		}

		ClearLevelScript(World->PersistentLevel);

		AWorldSettings* WorldSettings = World->GetWorldSettings();
		UBlueprint* ModeBlueprint = LoadBlueprint(Template.Mode);
		if (!WorldSettings || !ModeBlueprint || !ModeBlueprint->GeneratedClass)
		{
			OutError = FText::FromString(TEXT("Template GameMode could not be resolved."));
			return false;
		}
		WorldSettings->Modify();
		WorldSettings->DefaultGameMode = ModeBlueprint->GeneratedClass;
		WorldSettings->MarkPackageDirty();

		if (Template.bNeedsPlayerStart)
		{
			APlayerStart* PlayerStart = World->SpawnActor<APlayerStart>(StartTransform.GetLocation(), StartTransform.Rotator());
			if (!PlayerStart)
			{
				OutError = FText::FromString(TEXT("Could not create a PlayerStart for the template map."));
				return false;
			}
		}

		if (Template.bNeedsCamera)
		{
			ACameraActor* Camera = World->SpawnActor<ACameraActor>(CameraTransform.GetLocation(), CameraTransform.Rotator());
			if (!Camera || !Camera->GetCameraComponent())
			{
				OutError = FText::FromString(TEXT("Could not create a standard Camera Actor for the template map."));
				return false;
			}
			Camera->GetCameraComponent()->SetFieldOfView(Template.CameraFov);
		}

		if (Template.bNeedsLighting)
		{
			const EGKitLightingType LightingTypes[] = {
				EGKitLightingType::DirectionalLight,
				EGKitLightingType::SkyLight,
				EGKitLightingType::SkyAtmosphere,
				EGKitLightingType::HeightFog,
				EGKitLightingType::PostProcess
			};
			for (EGKitLightingType LightingType : LightingTypes)
			{
				const FGKitLightingOperationResult Result = FGKitLightingEditorTools::CreateActor(LightingType);
				if (!Result.bSucceeded)
				{
					OutError = FText::Format(FText::FromString(TEXT("Could not apply the GKit Lighting Preset to a template Actor: {0}")), Result.Message);
					return false;
				}
			}
		}

		World->MarkPackageDirty();
		if (!SaveAssetObject(World))
		{
			OutError = FText::FromString(TEXT("Could not save the cleaned GKit map template through the Editor asset subsystem."));
			return false;
		}
		return true;
	}

	UObject* DuplicateAssetIfMissing(const FString& SourceObjectPath, const FString& DestinationObjectPath)
	{
		if (AssetExists(DestinationObjectPath))
		{
			return StaticLoadObject(UObject::StaticClass(), nullptr, *DestinationObjectPath);
		}
		UObject* Source = StaticLoadObject(UObject::StaticClass(), nullptr, *SourceObjectPath);
		if (!Source)
		{
			return nullptr;
		}
		const FString DestinationPackage = ObjectPathToPackage(DestinationObjectPath);
		const FString DestinationFolder = FPackageName::GetLongPackagePath(DestinationPackage);
		const FString AssetName = FPackageName::GetShortName(DestinationPackage);
		const FString DestinationDirectory = FPackageName::LongPackageNameToFilename(DestinationFolder, TEXT(""));
		IFileManager::Get().MakeDirectory(*DestinationDirectory, true);
		return FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().DuplicateAsset(AssetName, DestinationFolder, Source);
	}

	bool ConfigurePluginApplicationConfigMaps(FText& OutReport)
	{
		const FString FrontendTemplate = FString::Printf(TEXT("%s/L_GKitFrontend.L_GKitFrontend"), TemplateFolder);
		const FString LoadingTemplate = FString::Printf(TEXT("%s/L_GKitLoading.L_GKitLoading"), TemplateFolder);
		const FString GameplayTemplate = FString::Printf(TEXT("%s/L_GKitGameplay.L_GKitGameplay"), TemplateFolder);
		for (const FString& MapPath : {FrontendTemplate, LoadingTemplate, GameplayTemplate})
		{
			if (!AssetExists(MapPath))
			{
				OutReport = FText::Format(FText::FromString(TEXT("Required GKit map template is missing: {0}")), FText::FromString(MapPath));
				return false;
			}
		}

		UGKitApplicationConfig* TemplateConfig = LoadObject<UGKitApplicationConfig>(nullptr, DefaultConfigPath);
		if (!TemplateConfig)
		{
			OutReport = FText::FromString(TEXT("Plugin DA_GKAppConfig could not be loaded."));
			return false;
		}

		const FSoftObjectPath DesiredFrontend(FrontendTemplate);
		const FSoftObjectPath DesiredLoading(LoadingTemplate);
		const FSoftObjectPath DesiredGameplay(GameplayTemplate);
		const bool bChanged = TemplateConfig->FrontendMap.ToSoftObjectPath() != DesiredFrontend
			|| TemplateConfig->LoadingMap.ToSoftObjectPath() != DesiredLoading
			|| TemplateConfig->DefaultGameMap.ToSoftObjectPath() != DesiredGameplay;
		if (bChanged)
		{
			TemplateConfig->Modify();
			TemplateConfig->FrontendMap = TSoftObjectPtr<UWorld>(DesiredFrontend);
			TemplateConfig->LoadingMap = TSoftObjectPtr<UWorld>(DesiredLoading);
			TemplateConfig->DefaultGameMap = TSoftObjectPtr<UWorld>(DesiredGameplay);
			TemplateConfig->MarkPackageDirty();
			if (!SaveAssetObject(TemplateConfig))
			{
				OutReport = FText::FromString(TEXT("Could not save plugin DA_GKAppConfig with plugin map-template references."));
				return false;
			}
		}

		OutReport = FText::FromString(bChanged
			? TEXT("Plugin DA_GKAppConfig now references the three plugin map templates.")
			: TEXT("Plugin DA_GKAppConfig already references the three plugin map templates."));
		return true;
	}
}

namespace
{
	bool InitializeProjectApplicationConfigInternal(FText& OutReport)
	{
		UGKitProjectSettings* ProjectSettings = GetMutableDefault<UGKitProjectSettings>();
		const FString Root = ProjectSettings ? ProjectSettings->GetProjectContentRoot() : FString();
		if (Root.IsEmpty())
		{
			OutReport = FText::FromString(TEXT("ProjectContentRoot is empty; the project Application Config cannot be created."));
			return false;
		}

		for (const TCHAR* SourceMap : {FrontendSource, LoadingSource, GameplaySource})
		{
			if (!AssetExists(SourceMap))
			{
				OutReport = FText::Format(FText::FromString(TEXT("Existing project map is missing: {0}")), FText::FromString(SourceMap));
				return false;
			}
		}

		const FString ProjectConfigObjectPath = FString::Printf(TEXT("%sData/Configuration/%s.%s"), *Root, ProjectConfigName, ProjectConfigName);
		const bool bProjectConfigExisted = AssetExists(ProjectConfigObjectPath);
		UGKitApplicationConfig* ProjectConfig = Cast<UGKitApplicationConfig>(DuplicateAssetIfMissing(DefaultConfigPath, ProjectConfigObjectPath));
		if (!ProjectConfig)
		{
			OutReport = FText::FromString(TEXT("Could not create a project-owned Application Config copy."));
			return false;
		}

		bool bConfigChanged = false;
		if (!bProjectConfigExisted)
		{
			ProjectConfig->FrontendMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(FrontendSource));
			ProjectConfig->LoadingMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(LoadingSource));
			ProjectConfig->DefaultGameMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(GameplaySource));
			bConfigChanged = true;
		}
		else
		{
			const FString LegacyFrontend = Root + TEXT("Maps/L_GKitFrontend.L_GKitFrontend");
			const FString LegacyLoading = Root + TEXT("Maps/L_GKitLoading.L_GKitLoading");
			const FString LegacyGameplay = Root + TEXT("Maps/L_GKitGameplay.L_GKitGameplay");
			if (ProjectConfig->FrontendMap.ToSoftObjectPath().ToString() == LegacyFrontend)
			{
				ProjectConfig->FrontendMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(FrontendSource));
				bConfigChanged = true;
			}
			if (ProjectConfig->LoadingMap.ToSoftObjectPath().ToString() == LegacyLoading)
			{
				ProjectConfig->LoadingMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(LoadingSource));
				bConfigChanged = true;
			}
			if (ProjectConfig->DefaultGameMap.ToSoftObjectPath().ToString() == LegacyGameplay)
			{
				ProjectConfig->DefaultGameMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(GameplaySource));
				bConfigChanged = true;
			}
		}

		if (bConfigChanged)
		{
			ProjectConfig->Modify();
			ProjectConfig->MarkPackageDirty();
			if (!SaveAssetObject(ProjectConfig))
			{
				OutReport = FText::FromString(TEXT("Could not save the project Application Config copy."));
				return false;
			}
		}

		const FSoftObjectPath ProjectConfigPath(ProjectConfigObjectPath);
		if (ProjectSettings->DefaultApplicationConfig.ToSoftObjectPath() != ProjectConfigPath)
		{
			ProjectSettings->DefaultApplicationConfig = TSoftObjectPtr<UGKitApplicationConfig>(ProjectConfigPath);
			const FString DefaultGameConfigFilename = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultGame.ini"));
			GConfig->SetString(
				TEXT("/Script/GameKitFramework.GKitProjectSettings"),
				TEXT("DefaultApplicationConfig"),
				*ProjectConfigPath.ToString(),
				*DefaultGameConfigFilename);
			GConfig->Flush(false, *DefaultGameConfigFilename);
		}

		OutReport = FText::FromString(FString::Printf(
			TEXT("Project Settings now use %s. The local config references the existing project maps L_Main, L_Loading, and L_MigrationProof; no project maps were duplicated."),
			*ProjectConfigObjectPath));
		return true;
	}

	void CompleteMapTemplateJob()
	{
		if (!ActiveMapTemplateJob.IsValid())
		{
			return;
		}

		TSharedPtr<FGKitMapTemplateJob> Job = ActiveMapTemplateJob;
		if (Job->Failure.IsEmpty())
		{
			FText ConfigReport;
			if (!ConfigurePluginApplicationConfigMaps(ConfigReport))
			{
				Job->Failure = ConfigReport;
			}
			else
			{
				Job->Results.Add(ConfigReport.ToString());
			}
		}

		const bool bSucceeded = Job->Failure.IsEmpty();
		const FString Summary = bSucceeded
			? FString::Join(Job->Results, TEXT("\n"))
			: Job->Failure.ToString() + (Job->Results.IsEmpty() ? FString() : TEXT("\n") + FString::Join(Job->Results, TEXT("\n")));
		if (bSucceeded)
		{
			UE_LOG(LogTemp, Display, TEXT("GKit map template operation completed:\n%s"), *Summary);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("GKit map template operation failed:\n%s"), *Summary);
		}

		if (FSlateApplication::IsInitialized())
		{
			FNotificationInfo Notification(FText::FromString(Summary));
			Notification.ExpireDuration = 8.0f;
			FSlateNotificationManager::Get().AddNotification(Notification);
		}
		ActiveMapTemplateJob.Reset();
	}

	void ProcessMapTemplatePostTick(float DeltaSeconds)
	{
		if (GEngine && MapTemplatePostTickHandle.IsValid())
		{
			GEngine->OnPostEditorTick().Remove(MapTemplatePostTickHandle);
			MapTemplatePostTickHandle.Reset();
		}
		if (!ActiveMapTemplateJob.IsValid())
		{
			return;
		}

		FGKitMapTemplateJob& Job = *ActiveMapTemplateJob;
		if (Job.bRestoreOriginal)
		{
			if (!Job.OriginalFilename.IsEmpty() && !FEditorFileUtils::LoadMap(Job.OriginalFilename, false, false) && Job.Failure.IsEmpty())
			{
				Job.Failure = FText::FromString(TEXT("Templates were created, but the original Editor level could not be restored."));
			}
			if (!Job.Failure.IsEmpty() && Job.CreatedTemplatePaths.Contains(Job.FailedTemplatePath))
			{
				if (UEditorAssetSubsystem* AssetSubsystem = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr)
				{
					AssetSubsystem->DeleteAsset(Job.FailedTemplatePath);
				}
			}
			CompleteMapTemplateJob();
			return;
		}

		while (Job.NextMapIndex < UE_ARRAY_COUNT(MapTemplateSources))
		{
			const FMapTemplateSource& Template = MapTemplateSources[Job.NextMapIndex];
			const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), TemplateFolder, Template.Name, Template.Name);
			if (Job.CreatedTemplatePaths.Contains(ObjectPath) || !AssetExists(ObjectPath))
			{
				break;
			}
			Job.Results.Add(FString::Printf(TEXT("Kept existing template: %s"), *ObjectPath));
			++Job.NextMapIndex;
		}

		if (Job.NextMapIndex >= UE_ARRAY_COUNT(MapTemplateSources))
		{
			Job.bRestoreOriginal = true;
			MapTemplatePostTickHandle = GEngine->OnPostEditorTick().AddStatic(&ProcessMapTemplatePostTick);
			return;
		}

		const FMapTemplateSource& Template = MapTemplateSources[Job.NextMapIndex];
		const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), TemplateFolder, Template.Name, Template.Name);
		const FString PackageName = ObjectPathToPackage(ObjectPath);
		const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());
		if (!FEditorFileUtils::LoadMap(Filename, false, false))
		{
			Job.Failure = FText::Format(FText::FromString(TEXT("Could not open map template {0}.")), FText::FromString(ObjectPath));
			Job.FailedTemplatePath = ObjectPath;
			Job.bRestoreOriginal = true;
			MapTemplatePostTickHandle = GEngine->OnPostEditorTick().AddStatic(&ProcessMapTemplatePostTick);
			return;
		}

		if (!ConfigureLoadedTemplateMap(Template, Job.Failure))
		{
			Job.FailedTemplatePath = ObjectPath;
			if (Job.CreatedTemplatePaths.Contains(ObjectPath))
			{
				if (UWorld* CurrentWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
					CurrentWorld && CurrentWorld->GetOutermost()->GetName() == ObjectPathToPackage(ObjectPath))
				{
					SaveAssetObject(CurrentWorld);
				}
			}
			Job.bRestoreOriginal = true;
			MapTemplatePostTickHandle = GEngine->OnPostEditorTick().AddStatic(&ProcessMapTemplatePostTick);
			return;
		}
		Job.Results.Add(FString::Printf(TEXT("Created and cleaned template: %s"), *ObjectPath));
		++Job.NextMapIndex;
		MapTemplatePostTickHandle = GEngine->OnPostEditorTick().AddStatic(&ProcessMapTemplatePostTick);
	}

	bool StartMapTemplatePreparation(FText& OutReport)
	{
		if (ActiveMapTemplateJob.IsValid())
		{
			OutReport = FText::FromString(TEXT("A GKit map-template operation is already running."));
			return false;
		}
		if (!GEditor || !GEngine || !GEditor->GetEditorWorldContext().World())
		{
			OutReport = FText::FromString(TEXT("Unreal Editor has no active Editor World."));
			return false;
		}
		UWorld* CurrentWorld = GEditor->GetEditorWorldContext().World();
		if (CurrentWorld->GetOutermost()->IsDirty())
		{
			OutReport = FText::FromString(TEXT("Save or discard the current level changes before preparing map templates."));
			return false;
		}

		const FString OriginalPackage = CurrentWorld->GetOutermost()->GetName();
		const FString OriginalFilename = FPackageName::LongPackageNameToFilename(OriginalPackage, FPackageName::GetMapPackageExtension());
		if (OriginalFilename.IsEmpty() || !IFileManager::Get().FileExists(*OriginalFilename))
		{
			OutReport = FText::FromString(TEXT("Save the current level to disk before preparing map templates; the operation must be able to restore it afterward."));
			return false;
		}

		bool bHasMissingTemplates = false;
		for (const FMapTemplateSource& Template : MapTemplateSources)
		{
			bHasMissingTemplates |= !AssetExists(FString::Printf(TEXT("%s/%s.%s"), TemplateFolder, Template.Name, Template.Name));
		}
		if (!bHasMissingTemplates)
		{
			return ConfigurePluginApplicationConfigMaps(OutReport);
		}

		FText RoleError;
		if (!EnsureRoleAwareGameModes(RoleError))
		{
			OutReport = RoleError;
			return false;
		}

		TSharedPtr<FGKitMapTemplateJob> Job = MakeShared<FGKitMapTemplateJob>();
		Job->OriginalFilename = OriginalFilename;
		for (const FMapTemplateSource& Template : MapTemplateSources)
		{
			const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), TemplateFolder, Template.Name, Template.Name);
			if (AssetExists(ObjectPath))
			{
				continue;
			}
			if (!StaticLoadObject(UWorld::StaticClass(), nullptr, Template.Source))
			{
				OutReport = FText::Format(FText::FromString(TEXT("Source map is missing: {0}")), FText::FromString(Template.Source));
				return false;
			}
			UObject* Duplicated = DuplicateAssetIfMissing(Template.Source, ObjectPath);
			if (!Cast<UWorld>(Duplicated) || !SaveAssetObject(Duplicated))
			{
				OutReport = FText::Format(FText::FromString(TEXT("Could not duplicate source map into {0}.")), FText::FromString(ObjectPath));
				return false;
			}
			Job->CreatedTemplatePaths.Add(ObjectPath);
		}

		ActiveMapTemplateJob = Job;
		MapTemplatePostTickHandle = GEngine->OnPostEditorTick().AddStatic(&ProcessMapTemplatePostTick);
		OutReport = FText::FromString(TEXT("GKit map-template preparation started. The Editor will notify when plugin templates and DA_GKAppConfig are ready."));
		return true;
	}
}

static bool CreatePluginMapTemplatesInternal(FText& OutReport)
{
	return StartMapTemplatePreparation(OutReport);
}

FText UGKitProjectMapTemplateLibrary::CreatePluginMapTemplates()
{
	FText Report;
	if (!CreatePluginMapTemplatesInternal(Report))
	{
		return FText::Format(FText::FromString(TEXT("Error: {0}")), Report);
	}
	return Report;
}

FText UGKitProjectMapTemplateLibrary::InitializeProjectApplicationConfig()
{
	FText Report;
	if (!InitializeProjectApplicationConfigInternal(Report))
	{
		return FText::Format(FText::FromString(TEXT("Error: {0}")), Report);
	}
	return Report;
}
