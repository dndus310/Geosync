using UnrealBuildTool;

// Dedicated server target. Building it needs a source-built engine (UE 5.7.4 from GitHub);
// the launcher engine can only run the server through UnrealEditor.exe -server.
public class GeoSync50ServerTarget : TargetRules
{
	public GeoSync50ServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.AddRange(new string[] { "GeoMgrs", "GeoSync50" });
	}
}
