using System.IO;
using UnrealBuildTool;

// MGRS / UTM / local-frame conversions for GeoSync50.
// Wraps GeographicLib 2.7 (MIT, ThirdParty/GeographicLib) so the rest of the game never sees
// GeographicLib headers or its exceptions. Used by both the dedicated server and clients.
public class GeoMgrs : ModuleRules
{
	public GeoMgrs(ReadOnlyTargetRules Target) : base(Target)
	{
		// GeographicLib sources are compiled as part of this module. Keep UE's shared PCH out of
		// them, and let them throw: the wrapper catches GeographicLib::GeographicErr.
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		bEnableExceptions = true;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;

		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "ThirdParty", "GeographicLib", "include"));

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "NetCore" });
	}
}
