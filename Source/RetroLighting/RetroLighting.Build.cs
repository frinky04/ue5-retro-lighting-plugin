using UnrealBuildTool;

public class RetroLighting : ModuleRules
{
	public RetroLighting(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"RenderCore",
				"Renderer",
				"RHI",
				"Projects",
				"DeveloperSettings",
			}
			);
	}
}
