using UnrealBuildTool;

public class GeoSync50EditorTarget : TargetRules
{
	public GeoSync50EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.AddRange(new string[] { "GeoMgrs", "GeoSync50", "GeoSync50Editor" });
	}
}
