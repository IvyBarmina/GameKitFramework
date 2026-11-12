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
	}
}
