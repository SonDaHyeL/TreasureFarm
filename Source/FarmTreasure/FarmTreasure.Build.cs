using UnrealBuildTool;
public class FarmTreasure : ModuleRules
{
	public FarmTreasure(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "AssetRegistry" });
		if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("imm32.lib");
	}
}
