# AQUARIA — Development Log

Concise record of decisions, completed work, verification results and known issues. Newest entry first.

---

## 2026-12-05 — M1: Simulation core (no visuals)

### Decisions
- **Nitrogen basis:** ammonia, nitrite and nitrate are stored as **mg of N** (total mass in the tank), so conversion is exactly 1:1 and mass balance is testable. Total ammonia is displayed as NH3 (conversion in `AquariaSimUnits.h`). Full model: `Docs/SIMULATION_MODEL.md`.
- **Particulates:**
  - Particulates are split into degradable and inert dry mass, with organic N bound to the degradable part.
  - Trapped degradable waste keeps decomposing into ammonia until media are cleaned.
  - Inert waste is what clogs mechanical media.
- **Bacteria:** ammonia-oxidizing (AOB) and nitrite-oxidizing (NOB) populations mature separately per medium. Rates use Monod kinetics. AOB grows faster, so a new tank shows an ammonia spike, then a nitrite spike, then nitrate.
- **Fixed-step clock:** 60 game-second steps, a time scale of 60, real-delta clamp 0.25 s, at most 240 steps per frame (excess dropped and counted). All defaults are placeholders.
- **Filter model values** are copied into the filter state at installation. Whether to refresh them from data on load is decided in M4.
- **Tuning:** every balancing value is in `FAquariaSimTuning`, with validation. Values are placeholders unless commented as factual or approximate.
- **Deferred:**
  - Chemical media have no effect yet (Phase 4); slot and capacity are already in the data model.
  - Not yet modelled: plants, denitrification, heater and temperature drift, pH drift, free-ammonia toxicity, fish health effects, wear.

### Completed
- **`AquariaSim` public API:**
  - `AquariaSimUnits.h` and `AquariaSimTuning.h`.
  - State structs: `AquariaWaterState.h`, `AquariaFishState.h`, `AquariaFilterState.h`, `AquariaTankState.h` (tank state, nitrogen ledger, step report).
  - `AquariaSimClock.h`, `AquariaFiltration.h` and `AquariaTankSimulator.h`, with `Step`, `Feed`, `ApplyWaterChange`, `CleanMedia`, `InstallFilter`, `AddFish` and `GetClarityPercent`.
- All persistent entities carry stable GUIDs (tank, fish, filter, media slot). State types are USTRUCTs, ready for save/load in M4.
- 23 new automation tests (`Aquaria.Sim.*`) and `Docs/SIMULATION_MODEL.md`.

### Verification (all actually executed)
| Check | Result |
|---|---|
| `AquariaEditor` build | Succeeded (24 actions, 0 warnings) |
| `Aquaria` game build | Succeeded |
| Headless automation tests | **26/26 passed** (3 foundation + 23 simulation), 0 warnings or errors in the log, about 22 s |
| Nitrogen mass balance (30 days with feeding, overfeeding, water changes and cleaning) | Worst daily imbalance 1.25e-10 mg N out of 1,456 mg N added |
| Planted bugs (deliberately introduced, then reverted) | Bio filter removing nitrate, and clogging that raises flow: **6 tests failed as intended**. The test-runner script exited 1 |
| New-tank cycle (reference) | Ammonia peak 0.81 mg N/L on day 14, nitrite peak 1.64 mg N/L on day 27. Cycled by day 75 (ammonia 0.02, nitrite 0.04 mg N/L). Minimum O2 7.5 mg/L |

### Known issues / notes
- With the placeholder tuning, a 10-fish 250 L tank clogs the coarse sponge in about 7 weeks without a rinse (flow down to 10%, clarity 36%). This is intended as a diagnosable maintenance event, but tune it once playtesting starts.
- Not wired into the game yet. No world subsystem drives the clock, and there's no UI or persistence. Those arrive in M2–M4.
- Carried over from M0: path length (217/260 chars) and the GPU/driver issue. See the M0 entry.

### Next
- M2 — in the world:
  - tank actor with bounds and volume, and a camera with orbit, pan and zoom;
  - one compact filter actor bound to the tank simulation;
  - three placeholder fish species (data assets) swimming inside the tank;
  - feeding interaction, and a world subsystem driving `FAquariaSimClock`.

---

## 2026-12-04 — M0: Project foundation

### Decisions
- **Engine: Unreal Engine 5.8.3** (installed launcher build), approved by the user. Replaces the 5.7 proposed in the original pack. Version-specific APIs are checked against the installed 5.8 headers before use.
- **Location:** the repo root is the Unreal project root, in the existing workspace folder. Builds are verified at this path, but see *Path length* below.
- **Modules:**
  - `AquariaSim` is the simulation core. It depends only on Core and CoreUObject, with no actors, rendering or UI, so it stays deterministic and testable without a world.
  - `Aquaria` is the primary game module (presentation).
  - Further modules are added only when a slice needs them.
- **Tests:** Unreal automation tests (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`, `EAutomationTestFlags_ApplicationContextMask | ProductFilter`). Test paths start with `Aquaria.`, test files live in `Source/<Module>/Private/Tests/`, and tests run headless (`-nullrhi`).
- **Editor-only plugins:**
  - PythonScriptPlugin and EditorScriptingUtilities, so content can be created by repeatable scripts.
  - ModelingToolsEditorMode, which the template enables by default.
- **Rendering config:** the UE 5.8 blank-template defaults (DX12, SM6, static lighting disabled, virtual shadow maps). Visual choices (Lumen, Nanite, water, glass) wait until a representative GPU is available.
- **Source control:**
  - Git on branch `main`, with Git LFS for `.uasset`/`.umap` and art, audio and font binaries.
  - Generated folders and IDE files are ignored.
  - The original starter-pack zip is ignored, because its contents are committed at the root.

### Completed
- Git repo with LFS rules and `.gitignore`. The starter pack moved to the repo root (`CLAUDE.md`, `Docs/`, `Data/`, `Prompts/`, `Design_References/`).
- `Aquaria.uproject` and `Config/` (default map, editor startup map and default game mode wired up).
- `Source/`:
  - Game and editor targets.
  - Both modules with log categories `LogAquariaSim` and `LogAquaria`.
  - A minimal `AAquariaGameMode`.
- Startup map `/Game/Aquaria/Maps/L_Aquarium`, a neutral presentation space:
  - Contents: a movable sun, a real-time sky light, an atmosphere, a 20 m placeholder floor and a player start.
  - Created by `Scripts/Editor/CreateStartupMap.py`, which never overwrites an existing map.
- Foundation tests `Aquaria.Foundation.ModulesLoaded`, `.DefaultGameMode` and `.StartupMap`.
- Scripts: `Build.ps1`, `RunTests.ps1`, `RunEditorScript.ps1` and `GenerateProjectFiles.ps1`.

### Verification (all actually executed on the dev machine)
| Check | Result |
|---|---|
| `AquariaEditor` Win64 Development build | Succeeded: 16 actions, 0 warnings, 214 s (first build, includes shared PCHs) |
| `Aquaria` (game) Win64 Development build | Succeeded in 65 s and produced `Binaries/Win64/Aquaria.exe` |
| Headless startup-map creation (Python) | Map created. Log: 0 errors and 2 expected first-run warnings (the map and `Content/` didn't exist yet) |
| Headless automation tests | 3/3 passed. Test log: 0 errors, 0 warnings, about 22 s |
| Test-runner negative checks | With the map hidden, `StartupMap` fails and the script exits 1. A filter that matches no tests also exits 1 |
| VS Code project files | Generated (`Aquaria.code-workspace`, `.vscode/`), not committed |

**Not verified:** opening the editor UI, Play-In-Editor, or anything visual on this machine (see *GPU* below).

### Dev machine (audited 2026-12-04)
- Windows 11 Pro on an i7-8700 (6 cores, 12 threads) with 64 GB RAM. Visual Studio 2022 Build Tools 17.14, compiler 14.44.35229 (accepted by UE 5.8). Windows SDK 10.0.22621.
- Git 2.55 with LFS 3.7.1, Blender 5.3.0, and VS Code (no full Visual Studio IDE).
- **GPU:** Intel UHD 630 integrated graphics, driver 26.20.100.7642 (Jan 2020). This driver is on UE 5.8's own D3D12 deny list (`BaseHardware.ini` requires ≥ 31.0.101.2140 for this GPU generation). The machine is used over Remote Desktop.

### Known issues / risks
- **GPU:** this machine can't meaningfully check visuals or performance. Update the Intel driver (≥ 31.0.101.2140) before opening the editor UI. Performance targets need a representative discrete GPU.
- **Path length:** the longest generated path is already **217 of the 260 characters** Windows allows (`Intermediate/Build/.../SharedPCH...dep.json`), and long-path support is off. Deeper content, more modules, plugins and cooking will push past it. Moving the repo to a short path such as `D:\Dev\Aquaria` is recommended before the project grows. To move it: move the folder, delete `Binaries/`, `Intermediate/` and `Saved/`, then rebuild.
- **Test exit codes:** `UnrealEditor-Cmd` exits 0 even when tests fail. Always use `Scripts/RunTests.ps1`, which reads `Saved/Automation/Reports/index.json`, or check that report yourself.
- **Engine-written config:** on first launch the editor appended an `AndroidFileServer` block to `Config/DefaultEngine.ini`. This is standard engine behaviour and harmless.
- **Script policy:** PowerShell's machine policy is the Windows default (Restricted), so run the scripts with `powershell -ExecutionPolicy Bypass -File Scripts\<script>.ps1`.

### Next
- M1 — simulation core with no visuals: water state and units, fixed-step clock, feeding and waste input, filter flow, mechanical capture, and biological nitrification with maturity, plus tests. Awaiting approval.
