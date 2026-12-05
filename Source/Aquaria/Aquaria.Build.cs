using UnrealBuildTool;

// Primary game module: world-facing presentation (tank, fish, filter actors, camera, UI view
// models, save game). Simulation rules belong in AquariaSim, not here.
public class Aquaria : ModuleRules
{
	public Aquaria(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AquariaSim" });

		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings" });
	}
}
