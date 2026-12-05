# AQUARIA — Technical Architecture

## 1. Proposed Unreal structure
Use the actual Unreal project name and module naming established during setup. Suggested logical modules/folders:

- Core: game instance, game mode, shared types, subsystem registration.
- Aquarium: tank actors, tank dimensions, volume, boundaries, water volume.
- Construction: placement, snapping, validation, selection, undo/redo.
- Fish: fish actors, species definitions, movement, needs, compatibility.
- Plants: plant definitions, growth, trimming, nutrient interactions.
- Ecosystem: water state, simulation clock, chemistry, waste, algae, oxygen.
- Filtration: filter units, media, flow, mechanical/biological/chemical processing.
- Equipment: heaters, pumps, lighting, oxygenation, feeders.
- Economy: currency, unlocks, objectives, progression.
- UI: HUD, panels, charts, prompts, accessibility.
- SaveSystem: versioned save models, migration, stable IDs.
- Audio: ambience, UI feedback, equipment audio.
- Tests: automation/unit tests and data validation.

Do not create all modules immediately. Start with a clean project and only add structure when a vertical slice needs it.

## 2. C++ and Blueprint division
Use C++ for:
- Core state and simulation logic.
- Stable data structures and validation.
- Save/load and versioning.
- Reusable components and interfaces.
- Performance-sensitive systems.

Use Blueprint for:
- UI composition and animation.
- Camera and interaction tuning.
- Level scripting and presentation.
- Content assembly and designer-facing tuning.
- Simple event responses.

Do not place critical ecosystem math only in widget Blueprints.

## 3. Simulation clock
- Create a subsystem or manager that accumulates real elapsed time.
- Run ecosystem updates at a configurable fixed interval (example placeholder: every 1–5 game minutes, depending on game-time scale).
- Clamp catch-up work after pause or frame hitch.
- Separate simulation time scale from real frame delta.
- Emit events when important values cross thresholds.
- Store enough state to resume simulation after save/load.

## 4. Water state model
A tank state may contain:
- temperature_c
- ph
- ammonia_mg_l
- nitrite_mg_l
- nitrate_mg_l
- dissolved_oxygen_mg_l
- suspended_solids_index
- organic_waste_index
- water_volume_l
- alkalinity_dkh (optional later)
- last_water_change_fraction
- simulation_timestamp

Use explicit units in variable names or metadata. Clamp invalid values and log data errors.

## 5. System update order
Suggested fixed-step order:
1. Collect fish waste and uneaten food inputs.
2. Update mechanical filtration and suspended solids.
3. Update biological nitrification based on mature bio-media, oxygen, flow, temperature, and substrate availability.
4. Update chemical media effects and saturation.
5. Update plant uptake and growth inputs.
6. Update oxygen consumption and gas exchange/oxygenation.
7. Update temperature response from heaters/ambient conditions.
8. Update algae pressure and clarity.
9. Apply water changes and player maintenance events.
10. Validate state, record history, emit threshold events.

Document any intentional simplifications. Avoid double-counting waste or applying effects twice.

## 6. Fish movement
- Use a lightweight movement component with behavior states such as Wander, School, Feed, Avoid, Rest, and Recover.
- Use steering forces or target selection with collision avoidance.
- Avoid expensive per-fish world traces every frame.
- Use spatial partitioning or neighbor sampling if fish counts grow.
- Keep movement state independent from health simulation.
- Animation should include tail/body undulation, fin motion, and turning; use skeletal animation or procedural deformation appropriate to asset complexity.

## 7. Data model
Prefer Primary Data Assets or Data Tables for:
- Fish species
- Plant species
- Filter models
- Filter media
- Equipment
- Substrate and hardscape
- Tank presets
- Objectives and unlocks

Validate references and required ranges in editor or automated tests.

## 8. Save system
- Use a versioned save root with schema_version.
- Persist stable IDs for tank, fish, equipment, plants, and placed objects.
- Persist simulation state, filter media state, equipment condition, and progression.
- Never depend on runtime actor array ordering.
- Include migrations for schema changes.
- Test save/load after each major persistent feature.
- Consider a backup save slot and graceful recovery from corrupt data.

## 9. UI architecture
- Widgets observe view-model/state providers.
- Do not have widgets directly own simulation rules.
- Use events/delegates for refresh.
- Graph history should be sampled at a lower rate than render frames.
- All warnings should include a cause and suggested action.
- UI must support keyboard navigation and readable contrast.

## 10. Performance strategy
- Establish target hardware after environment inspection.
- Use LODs and culling for fish and plants.
- Use instanced meshes for repeated rocks, plants, and decorations where possible.
- Keep material complexity and translucent overdraw under control.
- Profile aquarium scenes with representative maximum content.
- Avoid per-frame full-world scans.
- Use Unreal Insights and built-in profiling tools before optimization.
