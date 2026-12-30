using UnrealBuildTool;
public class FarmTreasureTarget : TargetRules
{
	public FarmTreasureTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("FarmTreasure");
	}
}
