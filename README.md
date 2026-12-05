# AQUARIA — Claude Code Project Starter Pack

AQUARIA is a Windows PC aquarium management simulator built around beautiful, highly detailed aquariums, living aquatic ecosystems, thoughtful management, and approachable construction tools.

## Visual north star
- One beautiful aquarium is the visual centerpiece.
- Aquarium content should occupy roughly 75% of the primary gameplay screen.
- UI is subtle, elegant, readable, and secondary to the aquarium.
- No people or visitors in the visual direction or concept art.
- Filtration is mandatory gameplay, but equipment should be compact and visually unobtrusive.
- Avoid giant industrial filtration facilities and oversized technical-room imagery.
- Favor rich aquascaping: colorful fish, lush aquatic plants, rocks, sand, driftwood, realistic glass, soft caustics, and beautiful lighting.

## How to use this pack with Claude Code
1. Create a new Git repository and open its root folder in Claude Code.
2. Copy this pack's contents into the repository root.
3. Start Claude Code in plan mode and ask it to read `CLAUDE.md` and all files in `Docs/`.
4. Ask it to inspect the installed Unreal Engine version, project files, compilers, SDKs, and available hardware before making assumptions.
5. Have Claude propose a small first milestone and wait for approval before large implementation work.
6. Keep changes incremental, buildable, tested, and committed.

## Pack contents
- `CLAUDE.md` — persistent project rules and development workflow.
- `Docs/GAME_DESIGN_DOCUMENT.md` — vision, features, gameplay loops, systems, content, and progression.
- `Docs/TECHNICAL_ARCHITECTURE.md` — proposed Unreal architecture, simulation approach, data model, save system, and asset pipeline.
- `Docs/UI_UX_SPECIFICATION.md` — screen-by-screen UI behavior and visual rules.
- `Docs/FILTRATION_SYSTEM_SPEC.md` — mandatory water filtration design and simulation rules.
- `Docs/ART_AND_ASSET_PIPELINE.md` — art direction, asset standards, Blender-to-Unreal workflow.
- `Docs/ROADMAP_AND_ACCEPTANCE.md` — milestones, vertical slice, acceptance criteria, test plan.
- `Docs/RISK_REGISTER.md` — known technical and production risks.
- `Data/` — starter data schemas and example species/equipment records.
- `Prompts/` — ready-to-use prompts for Claude Code.
- `Design_References/` — generated concept images included in this archive.

## Building and testing (UE 5.8.3, Windows)
From the repo root:
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Build.ps1                 # build editor target
powershell -ExecutionPolicy Bypass -File Scripts\RunTests.ps1              # headless automation tests
powershell -ExecutionPolicy Bypass -File Scripts\GenerateProjectFiles.ps1  # VS Code workspace
```
Open `Aquaria.uproject` in Unreal Editor 5.8 to work in the editor. Decisions, verification results and known issues are in `Docs/DEVELOPMENT_LOG.md`.

## Important status
This is a detailed design and implementation specification, not a finished Unreal project. Claude Code must verify the installed engine/toolchain and create project files in the actual environment. Any numeric values in the starter data are balancing placeholders unless explicitly marked as factual biological guidance.
