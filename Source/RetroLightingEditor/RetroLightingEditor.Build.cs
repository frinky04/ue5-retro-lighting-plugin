using UnrealBuildTool;

public class RetroLightingEditor : ModuleRules
{
	public RetroLightingEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"RetroLighting",
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"UnrealEd",
				"AssetRegistry",
				"ContentBrowser",
				"ToolMenus",
				"Slate",
				"SlateCore",
				"Projects",
				"RenderCore",
				"RHI",
				"PhysicsCore",
				"DeveloperSettings",
			}
			);
	}
}
