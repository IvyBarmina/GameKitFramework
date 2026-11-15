using UnrealBuildTool;

public class GameKitFramework : ModuleRules
{
	public GameKitFramework(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
			"UMG",
			"CommonUI",
			"CommonInput",
			"GameplayTags",
			"EnhancedInput",
			"InputCore"
		});

		PrivateDependencyModuleNames.Add("Projects");

		RuntimeDependencies.Add("$(PluginDir)/Content/Data/Configuration/*.ini", StagedFileType.UFS);
	}
}
