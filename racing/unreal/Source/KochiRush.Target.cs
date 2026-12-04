using UnrealBuildTool;

public class KochiRushTarget : TargetRules
{
	public KochiRushTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("KochiRush");
	}
}
