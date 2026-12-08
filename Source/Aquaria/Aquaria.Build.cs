using UnrealBuildTool;

// Primary game module: world-facing presentation (tank, fish, filter actors, camera, UI view
// models, save game). Simulation rules belong in AquariaSim, not here.
public class Aquaria : ModuleRules
{
	public Aquaria(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// AudioMixer: the sounds are synthesized in code (Audio/UAquariaSynthComponent, a USynthComponent; M26).
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AquariaSim", "AudioMixer" });

		// Json: save files (Save/AquariaSaveCodec), and the content tests compare the imported assets with Data/*.json.
		// Slate, SlateCore: the game UI (SAquariaHud) is built in Slate, so it needs no assets.
		// RHI, RenderCore: the capture run's frame and GPU times and the adapter's name (Diagnostics, M28).
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "Json", "Slate", "SlateCore", "RHI", "RenderCore" });

		if (Target.bBuildEditor)
		{
			// UnrealEd: the tank identity's editor hooks (deleted package files), and the editor-only
			// tests that drive the editor's own copy, paste, undo and saves. MeshDescription and
			// StaticMeshDescription: the tests read the engine's placeholder meshes and the art's
			// source meshes (vertex positions and colours).
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MeshDescription", "StaticMeshDescription" });
		}
	}
}
