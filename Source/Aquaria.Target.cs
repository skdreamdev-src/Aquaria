using UnrealBuildTool;
using System.Collections.Generic;

public class AquariaTarget : TargetRules
{
	public AquariaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.AddRange(new string[] { "Aquaria", "AquariaSim" });
	}
}
