using UnrealBuildTool;

// Editor-only tools: building the collision Landscape from the baked terrain. Never in game or server builds.
public class GeosyncEditor : ModuleRules
{
	public GeosyncEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Landscape", "UnrealEd" });
	}
}
