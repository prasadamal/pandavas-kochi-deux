using UnrealBuildTool;

public class KochiRushEditorTarget : TargetRules
{
	public KochiRushEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("KochiRush");
	}
}
