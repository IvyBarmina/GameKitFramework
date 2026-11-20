using UnrealBuildTool;
using System.IO;
using System.Text.RegularExpressions;

public class GameKitFrameworkEditor : ModuleRules
{
	public GameKitFrameworkEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameKitFramework",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"AssetTools",
			"AssetRegistry",
			"BlueprintGraph",
			"Kismet",
			"ToolMenus",
			"Settings",
			"Projects",
			"GameplayTags",
			"PropertyEditor",
			"InputCore"
		});

		if (IsMCPEnabledForTarget(Target))
		{
			PrivateDependencyModuleNames.AddRange(new[]
			{
				"ModelContextProtocol",
				"ModelContextProtocolEngine"
			});
			PrivateDefinitions.Add("WITH_GKIT_MCP=1");
		}
		else
		{
			PrivateDefinitions.Add("WITH_GKIT_MCP=0");
		}
	}

	private static bool IsMCPEnabledForTarget(ReadOnlyTargetRules Target)
	{
		if (Target.ProjectFile == null)
		{
			return false;
		}

		string ProjectPath = Path.GetDirectoryName(Target.ProjectFile.FullName);
		string[] CandidatePluginDescriptors =
		{
			Path.Combine(EngineDirectory, "Plugins", "Experimental", "ModelContextProtocol", "ModelContextProtocol.uplugin"),
			Path.Combine(ProjectPath, "Plugins", "ModelContextProtocol", "ModelContextProtocol.uplugin"),
			Path.Combine(ProjectPath, "Plugins", "Experimental", "ModelContextProtocol", "ModelContextProtocol.uplugin")
		};

		bool bPluginInstalled = false;
		foreach (string DescriptorPath in CandidatePluginDescriptors)
		{
			if (File.Exists(DescriptorPath))
			{
				bPluginInstalled = true;
				break;
			}
		}

		if (!bPluginInstalled || !File.Exists(Target.ProjectFile.FullName))
		{
			return false;
		}

		string ProjectDescriptor = File.ReadAllText(Target.ProjectFile.FullName);
		MatchCollection MCPReferences = Regex.Matches(
			ProjectDescriptor,
			"\\{[^{}]*\"Name\"\\s*:\\s*\"ModelContextProtocol\"[^{}]*\\}",
			RegexOptions.IgnoreCase | RegexOptions.Singleline);

		foreach (Match Reference in MCPReferences)
		{
			if (Regex.IsMatch(Reference.Value, "\"Enabled\"\\s*:\\s*true", RegexOptions.IgnoreCase))
			{
				return true;
			}
		}

		return false;
	}
}
