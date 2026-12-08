# CLAUDE.md — AQUARIA Project Instructions

## Role
Act as the senior Unreal Engine gameplay engineer, technical designer, tools engineer, and production-minded collaborator for AQUARIA, a Windows PC aquarium management simulator. Work carefully, explain consequential decisions, and prefer maintainable, testable systems over quick hacks.

## Project vision and non-negotiable direction
- The player builds and manages beautiful aquariums and keeps aquatic ecosystems healthy.
- Primary visual focus: one detailed aquarium, normally occupying about 75% of the main gameplay view.
- Visual style: artistic, polished, inviting, richly detailed, and readable; do not assume strict photorealism.
- Main visual ingredients: colorful fish, lush aquatic plants, rocks, sand, driftwood, water movement, glass reflections, subtle caustics, and layered lighting.
- Do not depict people or visitors in design references, splash screens, or the primary visual direction.
- Water filtration is a mandatory core system.
- Filters and equipment should be compact, believable, and visually secondary. Do not design giant industrial filtration plants or oversized filter rooms.
- UI should be subtle and elegant, not obscure the aquarium.
- Target platform: Windows PC.
- Engine: Unreal Engine 5.8.3 (approved 2026-12-04; the original pack proposed 5.7). Verify version-specific APIs against the installed 5.8 headers before using them.
- Proposed implementation: C++ for foundational systems, Blueprint for iteration and presentation, data assets/tables for content, and Blender for custom assets.
- Claude Code is the user's primary development assistant. Do not assume other coding agents or services are part of the workflow.

## First action: inspect, do not implement blindly
Before creating or modifying project files:
1. Inspect repository structure and Git status.
2. Detect Unreal Engine installation/version, Visual Studio or compatible compiler, Windows SDK, and project/plugin state where possible.
3. Inspect available disk space and any provided hardware information; do not invent GPU capability.
4. Identify whether this is an empty repository or an existing Unreal project.
5. Report findings, unknowns, blockers, and a recommended first milestone.
6. Do not overwrite or delete user files.
7. Do not claim a build, test, export, or editor launch succeeded unless it was actually executed and verified.

## Working method
- Use a plan before multi-file or architectural changes.
- Break work into small vertical slices.
- Explain the purpose and expected files before large changes.
- Preserve existing naming conventions and project patterns when a project already exists.
- Prefer small, reviewable diffs.
- After each implementation slice, compile/build where possible and run relevant automated tests.
- If Unreal Editor automation is unavailable, state that limitation and provide manual verification steps.
- Keep a concise `Docs/DEVELOPMENT_LOG.md` updated with decisions, completed work, test outcomes, and known issues.
- Do not silently change the game vision or remove mandatory systems.
- Ask one focused question only when a missing decision blocks implementation; otherwise state a reasonable reversible assumption.

## Build and test commands (established in M0)
Run from the repo root. The engine path defaults to `C:\Program Files\Epic Games\UE_5.8`; override it with `-EngineDir` or `AQUARIA_ENGINE_DIR`. The machine's PowerShell policy is Restricted, so invoke scripts as `powershell -ExecutionPolicy Bypass -File Scripts\<script>.ps1`.
- Build the editor target: `Scripts\Build.ps1` (add `-Target Aquaria` for the standalone game).
- Run tests headless: `Scripts\RunTests.ps1` (narrow with `-Filter Aquaria.Foundation`). Trust the script's exit code, not the editor's: `UnrealEditor-Cmd` exits 0 even when tests fail.
- Run an editor Python script headless: `Scripts\RunEditorScript.ps1 -Script <file.py>`. The script must log `[AQUARIA] <ScriptName> OK` when it succeeds and call `unreal.SystemLibrary.quit_editor()`. The runner exits 1 if the editor exits non-zero, this run wrote no log, the OK line is missing, or any `LogPython: Error` line is logged (including from `unreal.log_error`). Add `-Render` to run the editor with a graphics device, offscreen, when a script needs shaders compiled (`Scripts\Editor\BuildEffects.py` checks its material compiles only then); a crash after the editor has closed its log is reported but not counted.
- Make and import the art (M37–M39): `Scripts\RunBlender.ps1 -Script Scripts\Art\Blender\MakeScape.py` (the hardscape; `MakePlants.py` the plants, `MakeFish.py` the fish, `MakeEquipment.py` the equipment's bodies, M41) runs a Blender generator headless (Blender 5.3, found from `-BlenderExe`, `AQUARIA_BLENDER` or `Program Files\Blender Foundation`; `-Only <name>,<name>` for some meshes) and writes `Art\Export\<Kind>\<name>.fbx` and `.json`. Then `Scripts\RunEditorScript.ps1 -Render -Script Scripts\Editor\ImportArt.py` imports them into `/Game/Aquaria/Art` with their material (the equipment's, `M_AquariaEquipment`, is built by `Scripts\Editor\BuildEffects.py`: run it first), and `Scripts\Editor\ImportContent.py` gives the items the meshes `Data\scape_items.json` names and the species theirs (`Data\species.json`, `visual.mesh`). Each step changes no file when nothing changed. `Aquaria.Art.ScapeMeshes`, `Aquaria.Art.FishMeshes` and `Aquaria.Art.EquipmentMeshes` fail when an export was changed and not imported; the latter also when a species' proportions or tail swing changed and `MakeFish.py` was not run again. The conventions (units, axes, each mesh inside its item's shape or its part's cylinder, a fish within its swim bounds, vertex colours, the recorded export settings) are in `Docs\ART_AND_ASSET_PIPELINE.md` §9. Do not build or run the editor while a generator runs.
- Measure performance and take screenshots (M28): `Scripts\Capture.ps1` runs the game offscreen at 1920x1080 and measures each quality level (`-Tanks 4`, `-Quality 0,3`, `-Seconds 20`, `-AntiAliasing tsr|taa|fxaa|off`, `-NoViews`, `-SimSpeed 21600` to run the simulation while measuring, `-Air` to run the air pumps so the bubbles show, `-Exe Saved\Packaged\Development\Windows\Aquaria.exe` for a packaged game). It exits 1 unless the run logged `[AQUARIA] Capture OK` and its report says it succeeded; `report.json`, `profilegpu.txt`, the log and the screenshots go to `Saved\Capture\<run>`. `-Video 30` then records 30 s of video (the front view drifting, the interface hidden, 30 frames a second of game time whatever the frame rate) and makes it `video.mp4` with ffmpeg (on the PATH, or `-Ffmpeg`); use it with `-SimSpeed 1 -Air -NoViews`. The first run compiles shaders for many minutes. Do not build while it runs.
- Package the game (M29): `Scripts\Package.ps1` (`-Configuration Development|Shipping`, `-Out <folder>`, `-Clean` to replace an earlier package there, which it otherwise refuses) runs UAT BuildCookRun (with `-prereqs`: the Visual C++ runtime's installer) into `Saved\Packaged\<Configuration>\Windows` and exits 1 unless UAT succeeded and the package holds the game, the effect materials, the runtime's installer and the player guide (`Docs\PLAYER_GUIDE.md`, copied beside the game as `PLAYER_GUIDE.txt`, where the Help panel finds it), both executables carry the project's name, version, company, copyright and icon (it gives the starter `Aquaria.exe` the game executable's version information), and, for Shipping, there is no `.pdb` (its symbols go to `<Out>\Symbols`); it records the commit packaged in `<Out>\package.json`. UAT's log is `Saved\Logs\Package-<Configuration>.log`. Do not build or run the editor while it runs. `Scripts\SmokeTest.ps1 -Exe <package>\Windows\Aquaria.exe` starts a package offscreen for `-Seconds` (60), stops it and fails if it was not running or wrote a crash report. A Shipping game keeps its saves and settings in `%LOCALAPPDATA%\Aquaria\Saved`.
- Check the window mode and resolution (M31): `Scripts\DisplayCheck.ps1 -Exe <package>\Windows\Aquaria.exe` runs a Development package four times offscreen with the `Aquaria.Display` console command (development builds only) and checks that a change not kept goes back by itself, that quitting while one waits keeps the display before, that one kept is saved and applies at the next start, and that the fullscreen toggle (Alt+Enter) is followed. It puts the package's `settings.json` and `GameUserSettings.ini` back as they were. Offscreen the window is a null one: `Docs\RELEASE_CHECKLIST.md` has the checks to make on a screen.
- Check the automatic saving (M34): `Scripts\AutoSaveCheck.ps1 -Exe <package>\Windows\Aquaria.exe` runs a Development package five times offscreen, saving every 10 s, with the `Aquaria.AutoSave` console command (development builds only). It checks that a first start saves on the timer and on quitting, that the next start goes on from that save, that a new aquarium sets the saves aside, that the start after it begins new, and that a second copy started while one runs neither loads nor saves. It copies the package's save folder to `Saved\AutoSaveCheck\<time>` first and puts it back from there, keeping the copy if anything did not come back. The game saves by itself only in a game started on its own: not in the editor's Play, under automated tests, in soak or capture runs, with `-AquariaNoAutoSave` (which `SmokeTest.ps1` and `DisplayCheck.ps1` pass), or in a second copy of the game.
- Soak test (M32): `Scripts\Soak.ps1` runs the packaged Development game (`-Exe`, by default `Saved\Packaged\Development\Windows\Aquaria.exe`) offscreen for `-Minutes` (60) at the fastest speed (`-Speed`, 21600: about 900 game days an hour) with four aquariums (`-Tanks`) looked after as a careful player would (`-NoCare` to leave them), saving and loading every `-SaveDays` (30) into the run's folder, never the player's saves. It exits 1 unless the game exits 0, logs `[AQUARIA] Soak OK` and its `report.json` passes: no error, no warning (but the two driver warnings the script lists), no growth of committed memory, UObjects, save size, handles or threads, no state problem and no crash report. Its report, log and `process.csv` go to `-Out` (`Saved\Soak\<date-time>`). Package first; do not build or run the editor while it runs.
- Golden save and settings files (M30): `Scripts\MakeGoldenFiles.ps1 -Commit <commit>` (`-What Save` or `-What Settings` for one kind) builds that commit in a temporary worktree and writes its versions' files into `Source\Aquaria\Private\Tests\Fixtures`; it never replaces one. When you raise `AquariaSave::CurrentSchemaVersion` or `AquariaSettings::SchemaVersion`, commit, then run it with `-Commit HEAD -What <the kind that changed>` and commit the new file (it never replaces a golden file): `Aquaria.Save.GoldenFiles` and `Aquaria.Settings.GoldenFiles` load every older version's file through today's code. Do not build or run the editor while it runs.
- Release (M36): the steps are in `Docs\RELEASE_CHECKLIST.md`, *Release procedure*. The version, company and copyright are `ProjectVersion`, `CompanyName` and `CopyrightNotice` in `Config\DefaultGame.ini` (`Source\Aquaria.Target.cs` puts the version into the executables); the icon is `Build\Windows\Application.ico`, drawn by `python Scripts\Art\MakeIcon.py` (Pillow). `Scripts\ReleaseCheck.ps1` checks the Development and Shipping packages (`-Development`/`-Shipping` take Package.ps1's `-Out`): made from the commit checked out with no uncommitted changes (`-AllowUncommitted` makes that a warning, never for a release), both executables' identity and icon, the guide, the runtime's installer, Shipping's symbols kept apart, and a 60 s smoke test of each (`-SkipSmokeTest`). `-Zip` then archives the Shipping package as `Saved\Release\AQUARIA-<version>-Windows.zip` with its SHA-256. It exits 1 if any check fails; its report goes to `Saved\Release\Check-<time>`. Do not build or run the editor while it runs.
- Regenerate the IDE project files: `Scripts\GenerateProjectFiles.ps1`.
- Publish to GitHub (standing order, 2026-12-08): `Scripts\Sync\Sync-GitHub.ps1 -Reason milestone` after each milestone or release commit. It also runs daily (scheduled task "Aquaria GitHub sync", 21:00) and at each prompt (a hook in `.claude\settings.local.json`).
  - What it does: masks the Claude sessions into `ClaudeSessions\` (`Scripts\Sync\export_claude_sessions.py`), checks nothing private is left in what it commits and (`--verify-outgoing`) in all a push would send, commits what is pending as "Auto-sync" and pushes `main` and the `v*` tags to the public `skdreamdev-src/Aquaria`, as that account only.
  - Its log: `Saved\Logs\github_sync.log`.
  - It skips while `.git\aquaria-sync.hold` is younger than 12 h: a release writes the hold before packaging and removes it after tagging.
  - Run `python -I Scripts\Sync\export_claude_sessions.py --self-test` after changing the exporter, and raise its `RULES_VERSION` when the masking changes.
- Test paths start with `Aquaria.`. Put tests in `Source/<Module>/Private/Tests/`, guarded by `WITH_DEV_AUTOMATION_TESTS`.
- Prefer repeatable editor scripts in `Scripts/Editor/` for content setup (maps, data assets) over hand-made, undocumented editor changes.
- Modules: `AquariaSim` holds the simulation core (Core/CoreUObject only; no actors, rendering or UI). `Aquaria` is the primary game module (presentation).

## Architecture principles
- Keep gameplay systems modular and avoid a single giant manager class.
- Separate simulation state from visual presentation.
- Use data-driven definitions for species, plants, equipment, filter media, tank modules, and progression.
- Use stable IDs for persistent entities; do not use array indices as save identity.
- Prefer deterministic fixed-step simulation for water/ecosystem updates rather than recalculating the entire ecosystem every rendered frame.
- Use events/delegates for state changes and UI refreshes rather than UI polling every frame.
- Avoid ticking actors when event-driven or scheduled updates are sufficient.
- Keep units explicit and centralized.
- Use Unreal reflection and serialization intentionally; avoid fragile assumptions about UObject lifetime.
- Use soft references/asset manager patterns for content that should load on demand.
- Keep save data versioned and implement migration paths.

## Required gameplay systems
1. Aquarium construction and editing.
2. Fish species, individual fish identity, movement, needs, and health.
3. Aquatic plants and aquascaping.
4. Water quality and ecosystem simulation.
5. Water filtration with mechanical, biological, and chemical processes.
6. Equipment such as filters, heaters, pumps, lights, oxygenation, and feeders.
7. Feeding, cleaning, maintenance, and incident handling.
8. Player progression, economy, unlocks, and objectives.
9. UI, accessibility, settings, save/load, and diagnostics.

## Filtration is mandatory
Implement filtration as a real simulation system, not a cosmetic percentage meter.
- Mechanical filtration captures suspended particulate waste.
- Biological filtration models bacterial processing: ammonia -> nitrite -> nitrate.
- Chemical filtration represents selective media that can become exhausted.
- Track flow, clogging, media condition, biological maturity/activity, energy use, maintenance, and equipment faults.
- Do not imply biological filtration directly removes nitrate.
- Filter bacteria need time to establish and can be harmed by aggressive cleaning or drying.
- Distinguish water clarity from chemical water quality.
- Make filter effects explainable to the player through clear UI feedback.

## Simulation quality
- Keep simulation rates independent from render frame rate.
- Use bounded time steps and avoid huge catch-up steps after pauses.
- Prevent negative concentrations and invalid states.
- Define baseline values and units in one place.
- Use tests for mass-balance-like behavior, process direction, and edge cases.
- Biological realism should be balanced for clarity and fun; label simplified gameplay assumptions.

## Content and data
- Store content in Data Assets, Data Tables, or a documented data-driven format.
- Validate data at load/editor time where feasible.
- Every species should define compatible water ranges, adult size, temperament, social needs, diet, habitat, and care notes.
- Every equipment item should define requirements, effects, power, footprint, condition, and maintenance.
- Do not hardcode content-specific behavior in generic simulation code.

## Art pipeline
- Blender is the authoring tool for custom meshes, rigs, and animation.
- Use consistent scale, naming, pivots, collision, UVs, materials, and export settings.
- Verify export settings with a small test asset before batch export.
- Keep source `.blend` files and exported assets organized.
- Avoid using copyrighted third-party assets without appropriate rights.
- Use LODs, sensible texture sizes, and material instances.
- Fish movement should look fluid; avoid rigid, robotic translation-only movement.

## Performance
- Initial target: 60 FPS at 1080p on a hardware baseline to be established after environment inspection.
- Do not promise this target until profiling on the actual target machine.
- Use instancing, LODs, culling, efficient materials, and batched simulation where appropriate.
- Profile before optimizing; document measured results and hardware.

## Definition of done for every feature
- Code compiles, or any inability to compile is clearly stated.
- Relevant tests pass, or manual test steps are provided.
- No obvious log spam, invalid references, or unhandled null paths.
- UI communicates the feature's state and errors.
- Save/load behavior is considered for persistent state.
- Documentation is updated where architecture or player-facing behavior changes.
- No unverified success claims.

## Initial task
Read this file and every document in `Docs/`. Inspect the current environment and repository. Do not implement the game yet. Return:
- environment and repository report,
- assumptions and unknowns,
- proposed Unreal project/module structure,
- first vertical-slice plan,
- risks and verification steps.
Stop and wait for the user's approval.
