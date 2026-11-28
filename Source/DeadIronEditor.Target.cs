using UnrealBuildTool;

public class DeadIronEditorTarget : TargetRules
{
	public DeadIronEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DeadIron");
	}
}
