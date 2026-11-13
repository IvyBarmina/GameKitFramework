#include "Rendering/GKitRenderingBaseline.h"

#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Interfaces/IPluginManager.h"

namespace
{
	struct FApplyFileResult
	{
		bool bSucceeded = false;
		int32 ChangedKeyCount = 0;
		TArray<FString> ChangedSections;
		FString Error;
	};

	FString GetPluginTemplatePath(const TCHAR* Filename)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("GameKitFramework"));
		if (!Plugin.IsValid())
		{
			return FString();
		}

		return FPaths::Combine(Plugin->GetBaseDir(), TEXT("Config"), TEXT("RenderingBaseline"), Filename);
	}

	FApplyFileResult ApplyTemplate(const FString& TemplatePath, const FString& TargetPath)
	{
		FApplyFileResult Result;
		if (!FPaths::FileExists(TemplatePath))
		{
			Result.Error = FString::Printf(TEXT("Rendering template is missing: %s"), *TemplatePath);
			return Result;
		}
		if (!FPaths::FileExists(TargetPath))
		{
			Result.Error = FString::Printf(TEXT("Project config file is missing: %s"), *TargetPath);
			return Result;
		}

		FConfigFile Template;
		Template.Read(TemplatePath);
		if (Template.IsEmpty())
		{
			Result.Error = FString::Printf(TEXT("Rendering template is empty or unreadable: %s"), *TemplatePath);
			return Result;
		}

		FConfigFile Target;
		Target.Read(TargetPath);
		if (Target.IsEmpty())
		{
			Result.Error = FString::Printf(TEXT("Project config file is empty or unreadable: %s"), *TargetPath);
			return Result;
		}

		for (const TPair<FString, FConfigSection>& TemplateSection : Template)
		{
			const FString& SectionName = TemplateSection.Key;
			for (const TPair<FName, FConfigValue>& TemplateEntry : TemplateSection.Value)
			{
				const FString Key = TemplateEntry.Key.ToString();
				const FString Value = TemplateEntry.Value.GetValue();
				FString ExistingValue;
				const bool bHadValue = Target.GetString(*SectionName, *Key, ExistingValue);
				TArray<FConfigValue> ExistingValues;
				if (const FConfigSection* ExistingSection = Target.FindSection(SectionName))
				{
					ExistingSection->MultiFind(FName(*Key), ExistingValues, true);
				}
				const bool bValueChanged = ExistingValues.Num() != 1
					|| !bHadValue
					|| !ExistingValue.TrimStartAndEnd().Equals(Value.TrimStartAndEnd(), ESearchCase::IgnoreCase);
				if (!bValueChanged)
				{
					continue;
				}

				Target.SetString(*SectionName, *Key, *Value);
				if (!Target.UpdateSinglePropertyInSection(*TargetPath, *Key, *SectionName))
				{
					Result.Error = FString::Printf(TEXT("Failed to update '%s' in [%s] in %s."), *Key, *SectionName, *TargetPath);
					return Result;
				}

				if (bValueChanged)
				{
					++Result.ChangedKeyCount;
					Result.ChangedSections.AddUnique(SectionName);
				}
			}
		}

		Result.ChangedSections.Sort();
		Result.bSucceeded = true;
		return Result;
	}

	FString JoinSections(const TArray<FString>& Sections, const TCHAR* Prefix = TEXT(""))
	{
		TArray<FString> Labels;
		for (const FString& Section : Sections)
		{
			const int32 AtIndex = Section.Find(TEXT("@"));
			Labels.AddUnique(AtIndex == INDEX_NONE ? Section : Section.Left(AtIndex));
		}
		Labels.Sort();

		if (Labels.IsEmpty())
		{
			return FString();
		}
		return FString::Printf(TEXT("%s%s"), Prefix, *FString::Join(Labels, TEXT(", ")));
	}
}

FGKitRenderingBaselineResult FGKitRenderingBaseline::Apply()
{
	FGKitRenderingBaselineResult Result;
	const FString EngineTemplatePath = GetPluginTemplatePath(TEXT("ProjectRendering.ini"));
	const FString ScalabilityTemplatePath = GetPluginTemplatePath(TEXT("Scalability.ini"));
	if (EngineTemplatePath.IsEmpty() || ScalabilityTemplatePath.IsEmpty())
	{
		Result.Message = TEXT("GameKitFramework plugin is unavailable; Rendering Baseline was not applied.");
		return Result;
	}

	const FString ProjectConfigDir = FPaths::ProjectConfigDir();
	const FString EngineTargetPath = FPaths::Combine(ProjectConfigDir, TEXT("DefaultEngine.ini"));
	const FString ScalabilityTargetPath = FPaths::Combine(ProjectConfigDir, TEXT("DefaultScalability.ini"));

	FApplyFileResult EngineResult = ApplyTemplate(EngineTemplatePath, EngineTargetPath);
	if (!EngineResult.bSucceeded)
	{
		Result.Message = EngineResult.Error;
		return Result;
	}

	FApplyFileResult ScalabilityResult = ApplyTemplate(ScalabilityTemplatePath, ScalabilityTargetPath);
	if (!ScalabilityResult.bSucceeded)
	{
		Result.Message = FString::Printf(
			TEXT("DefaultEngine.ini was updated, but DefaultScalability.ini failed: %s"),
			*ScalabilityResult.Error);
		return Result;
	}

	Result.bSucceeded = true;
	const bool bAnyChanged = EngineResult.ChangedKeyCount > 0 || ScalabilityResult.ChangedKeyCount > 0;
	if (bAnyChanged)
	{
		const FString EngineSummary = EngineResult.ChangedKeyCount > 0
			? FString::Printf(TEXT("DefaultEngine.ini [RendererSettings]: %d keys"), EngineResult.ChangedKeyCount)
			: TEXT("DefaultEngine.ini: already current");
		const FString ScalabilitySummary = ScalabilityResult.ChangedKeyCount > 0
			? FString::Printf(TEXT("DefaultScalability.ini groups: %s (%d keys)"), *JoinSections(ScalabilityResult.ChangedSections), ScalabilityResult.ChangedKeyCount)
			: TEXT("DefaultScalability.ini: already current");
		Result.Message = FString::Printf(
			TEXT("Rendering Baseline applied. %s; %s. Restart Unreal Editor and allow shader permutations to recompile."),
			*EngineSummary,
			*ScalabilitySummary);
	}
	else
	{
		Result.Message = TEXT("Rendering Baseline is already current in DefaultEngine.ini and DefaultScalability.ini; no values changed, so no restart or shader recompilation is required.");
	}
	return Result;
}
