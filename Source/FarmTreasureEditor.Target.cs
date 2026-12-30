using UnrealBuildTool;
public class FarmTreasureEditorTarget : TargetRules
{
	public FarmTreasureEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("FarmTreasure");
	}
}
