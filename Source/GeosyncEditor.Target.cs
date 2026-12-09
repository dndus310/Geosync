using UnrealBuildTool;

public class GeosyncEditorTarget : TargetRules
{
	public GeosyncEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.AddRange(new string[] { "GeoMgrs", "Geosync", "GeosyncEditor" });
	}
}
