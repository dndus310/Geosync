using UnrealBuildTool;

// Client-only target (no server code paths). Needs a source-built engine, like the server target.
public class GeoSync50ClientTarget : TargetRules
{
	public GeoSync50ClientTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Client;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.AddRange(new string[] { "GeoMgrs", "GeoSync50" });
	}
}
