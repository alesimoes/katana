using UnrealBuildTool;

public class @@NAME@@EditorTarget : TargetRules
{
	public @@NAME@@EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("@@NAME@@");
	}
}
