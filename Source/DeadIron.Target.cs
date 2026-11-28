using UnrealBuildTool;

public class DeadIronTarget : TargetRules
{
	public DeadIronTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DeadIron");
	}
}
