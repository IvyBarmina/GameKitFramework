using UnrealBuildTool;

public class GameKitFrameworkEditor : ModuleRules
{
	public GameKitFrameworkEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"GameKitFramework"
		});
	}
}
