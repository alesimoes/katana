using UnrealBuildTool;

public class @@NAME@@Target : TargetRules
{
	public @@NAME@@Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("@@NAME@@");
	}
}
