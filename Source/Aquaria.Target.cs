using EpicGames.Core;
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

		// The game's version (M36), kept in one place: Config/DefaultGame.ini's ProjectVersion. It goes
		// into the executable's version resource (its FileVersion and ProductVersion text, in every
		// configuration, not only Shipping), beside the CompanyName, CopyrightNotice and ProjectName
		// the build reads from the same section. Scripts/ReleaseCheck.ps1 checks a package carries them.
		if (ProjectFile != null)
		{
			ConfigHierarchy GameIni = ConfigCache.ReadHierarchy(ConfigHierarchyType.Game, ProjectFile.Directory, Platform);
			if (GameIni.GetString("/Script/EngineSettings.GeneralProjectSettings", "ProjectVersion", out string ProjectVersion) && !string.IsNullOrEmpty(ProjectVersion))
			{
				BuildVersion = ProjectVersion;
			}
		}
		WindowsPlatform.bSetResourceVersions = true;
	}
}
