using UnrealBuildTool;

public class GeoSync50 : ModuleRules
{
	public GeoSync50(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "NetCore", "DeveloperSettings", "GeoMgrs", "CesiumRuntime"
		});
	}
}
