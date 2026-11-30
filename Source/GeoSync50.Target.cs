using UnrealBuildTool;

public class GeoSync50Target : TargetRules
{
	public GeoSync50Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.AddRange(new string[] { "GeoMgrs", "GeoSync50" });
	}
}
