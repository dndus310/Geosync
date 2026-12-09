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

		// Lobby screen (Slate, built in code); area editor (UMG parents of the DwoCanvas-made widgets, REST client).
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "UMG", "HTTP", "Json" });
	}
}
