using UnrealBuildTool;

// Simulation core: water state, units, fixed-step clock, filtration, waste and save data.
// Keep this module free of actors, components, rendering and UI so it stays deterministic and
// testable without a world. Presentation lives in the Aquaria module.
public class AquariaSim : ModuleRules
{
	public AquariaSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
	}
}
