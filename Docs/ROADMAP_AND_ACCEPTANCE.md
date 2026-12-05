# AQUARIA — Roadmap and Acceptance Criteria

## Phase 0 — Environment and project foundation
- Inspect repository and installed toolchain.
- Confirm Unreal version and C++ build environment.
- Create project with source control.
- Establish folder/naming conventions and build verification.
Acceptance: clean project opens and builds on the target machine; Git baseline exists.

## Phase 1 — First playable vertical slice
Scope:
- One room or neutral presentation space.
- One aquarium tank with boundaries and volume.
- Camera orbit/pan/zoom.
- Three fish species with distinct movement.
- Basic feeding interaction.
- Basic water state: temperature, pH, ammonia, nitrite, nitrate, oxygen, clarity.
- One compact working filter.
- Basic filtration panel and water status UI.
- Save/load of tank, fish, and filter state.
Acceptance:
- Player can inspect tank and fish.
- Fish swim without leaving tank or visibly intersecting major obstacles.
- Feeding changes hunger and waste inputs.
- Filter flow and media state affect water parameters.
- Biological conversion direction is correct.
- Save/load restores all persistent state.
- No critical errors in logs.

## Phase 2 — Construction and aquascaping
- Place substrate, rocks, driftwood, plants, and equipment.
- Placement preview, rotation, validation, undo/redo.
Acceptance: player can create and save a simple aquascape.

## Phase 3 — Expanded ecosystem
- Plant growth and trimming.
- More water chemistry interactions.
- Algae pressure and clarity.
- Compatibility and schooling.
Acceptance: systems interact predictably and can be explained in UI.

## Phase 4 — Equipment and maintenance
- Additional filter types/media.
- Heaters, pumps, lights, oxygenation, feeders.
- Maintenance and equipment failures.
Acceptance: equipment has meaningful trade-offs and persistence.

## Phase 5 — Progression and content
- Currency, unlocks, objectives, species encyclopedia.
- Additional tanks, species, plants, and equipment.
Acceptance: progression rewards healthy husbandry and creativity.

## Phase 6 — Polish, accessibility, optimization
- UI polish and accessibility.
- Audio, visual effects, camera presets.
- Profiling and optimization.
Acceptance: measured performance on documented hardware; no unverified FPS promises.

## Phase 7 — Release preparation
- Settings, packaging, crash/log review, save migration tests.
- Windows build verification.
- User-facing documentation.
Acceptance: reproducible packaged build and release checklist complete.

## Test strategy
- Unit tests for formulas and state transitions.
- Automation tests for placement, save/load, and interactions.
- Data validation for species/equipment definitions.
- Scenario tests for filter cycling, clogging, maintenance, and recovery.
- Manual visual checks for fish animation, camera, readability, and performance.
