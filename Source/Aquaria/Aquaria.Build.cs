using UnrealBuildTool;

// Primary game module: world-facing presentation (tank, fish, filter actors, camera, UI view
// models, save game). Simulation rules belong in AquariaSim, not here.
public class Aquaria : ModuleRules
{
	public Aquaria(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AquariaSim" });

		// Json: the content tests compare the imported assets with Data/*.json.
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "Json" });

		if (Target.bBuildEditor)
		{
			// UnrealEd: the tank identity's editor hooks (deleted package files), and the editor-only
			// tests that drive the editor's own copy, paste, undo and saves. MeshDescription: the
			// tests read the engine's placeholder meshes.
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MeshDescription" });
		}
	}
}
