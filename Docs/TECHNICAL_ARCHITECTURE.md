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

Implemented in M4: see §11, *Save and load*.

## 9. UI architecture
*As built in M3 and M6: see §11 (`AAquariaHUD`, the view builders, `SAquariaHud` and `UAquariaConstructionComponent`). Keyboard navigation is by hotkeys for now: the HUD's buttons don't take focus, so they can't be reached by Tab.*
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

## 11. Implemented structure (as of M12)
Sections 1–10 are the original proposal. This section records what exists.

### Modules
| Module | Depends on | Holds |
|---|---|---|
| `AquariaSim` | Core, CoreUObject | The deterministic simulation: units, tuning, state structs, the fixed-step clock, the tank simulator, the multi-tank host and the strict state validation a load uses. No actors, rendering, files or UI; tested without a world. |
| `Aquaria` | Engine, InputCore, EnhancedInput, AquariaSim (EngineSettings, Json, Slate and SlateCore privately; in editor builds also UnrealEd, privately, for the tank identity's editor hooks and the editor-only tests, and MeshDescription for the tests) | Everything in the world: tank, filter visual, aquascape, fish, camera, input, the HUD and its panels, saving and loading, data assets, and the presentation and content tests. |

### Class map
**Simulation core (`AquariaSim`)**
- `FAquariaTankSimulator`: pure functions over `FAquariaTankState` (`Step`, `Feed`, `ApplyWaterChange`, `CleanMedia`, and `ReplaceMedia` with its check `IsUsableMedium` (M11); for plants `AddPlant`, `UpdatePlant`, `RemovePlant`, `TrimPlant`, and `IsLightOn`, `GetLightLevel` and `GetPlantGrowthFactors` for explanations; `GetTintTransmission` and `GetLightInWater` (M11) for the tint and the light it leaves). `Feed` returns the dry food mass eaten (mg); pass an `FAquariaFeedResult*` to also get which fish ate how much and what was left over. `FAquariaSimulation::FeedTank` and `UAquariaSimulationSubsystem::FeedTank` return whether the tank was fed and fill an `FAquariaFeedResult&`; the subsystem also broadcasts it in `OnTankFed`.
- `FAquariaSimulation`: every tank of one world, keyed by `TankId`, stepped by one `FAquariaSimClock`. Holds the tuning and the water guidance. Maintenance by id: `ChangeTankWater`, `CleanTankMedia` and `ReplaceTankMedia` (M11) refuse unknown tanks, filters and slots and fractions outside (0, 1]. `ReplaceTankMedia` also refuses a medium of another process.
- `FAquariaWaterGuidance` and `FAquariaWaterAssessment`: the Safe/Caution/Danger thresholds (`SIMULATION_MODEL.md` §8.1) and the rating of one tank's water against them and the species it holds. Clarity is rated apart from chemistry.
- `FAquariaFiltration::GetBacterialMaturity`: each bacterial stage's maturity (ammonia- and nitrite-oxidising), weighted by capacity, so the UI can say which stage is behind.
- `AquariaIds`: stable child ids derived from a parent id and a name: the filter; its media slots, named by their medium; the starting fish, named by their species; the setup's aquascape items, named by their definition.
- `AquariaStateValidation::ValidateTank`: the checks a loaded tank state must pass. Ids present and unique (fish, filters, media slots across all filters, and aquascape items); each filter assigned to its tank; volume above 0, temperature 0–50 °C, pH 0–14, alkalinity −100 to 1000 mg/L as CaCO3 (M10: acid water holds a little negative alkalinity); every amount and ledger entry a finite number of at least 0; hunger, stress, pump condition, media resistance and bacterial maturity within 0–1; a living fish's health above 0 and at most 1 (M9); dead fish with ids no living fish shares and remains of at least 0; species table entries with usable ranges, listed once each; species, model and media ids set; a known filtration process; each aquascape item a usable state (`ValidateScapeItem`), and no items in a tank marked to take its aquascape from its setup; each plant (M7) on an aquascape item of its tank, one plant per item, with a usable spec, a full-grown mass above 0, mass, nitrogen and planting time of at least 0, and at most 10 times its full-grown size; plant litter, algae film and floating algae (M8), mass and nitrogen, of at least 0. It reports every problem, each with its place ("Tank …, fish 3 (…): Hunger must be within 0..1 (is 1.5)").
- `FAquariaSimulation::ReplaceTank`: replaces a registered tank's state (a load) and drops its last step report, which described the old state. It never adds a tank.
- `FAquariaScapeItemState` (`FAquariaTankState::ScapeItems`): one placed aquascape item: its id, its definition's content id, its pivot (the centre of the bottom of its shape, tank-local cm), its yaw and its scale. `bScapeFromSetup` marks a tank that has not taken its aquascape from its setup yet (a version 1 save). `FAquariaSimulation::PutScapeItem` adds or replaces one item by id, `RemoveScapeItem` removes one and `SetScape` replaces them all; each refuses an item that isn't a usable state (`AquariaStateValidation::ValidateScapeItem`: ids set, position within 1000 cm, finite yaw, scale above 0 and at most 100) and changes nothing. Where an item may stand is not the simulation's rule but the presentation's (`AquariaScapePlacement`).
- `FAquariaPlantState` (`FAquariaTankState::Plants`, M7): the living part of a plant item, keyed by the item's id, with the plant's spec (`FAquariaPlantSpec`, copied from the item's content), its full-grown and current dry mass and its nitrogen. The simulation keeps plants and plant items in step: `PutScapeItem(TankId, Item, PlantSpec)` plants a new plant item (at `NewPlantFullness`), rescales an existing plant with its item (keeping its fullness), and removes the plant of an item that is no longer a plant; `RemoveScapeItem` removes it; `SetScape(TankId, Items, PlantSpecs, Fullness)` does both for a whole aquascape; `SyncPlants` plants plant items that have no plant, refreshes the specs (keeping fullness) and removes the plants of items whose content is no longer a plant. `TrimPlant` and `TrimAllPlants` cut plants back. The model is in `SIMULATION_MODEL.md` §5. Shed leaves become the tank's plant litter (`PlantLitterMg`, `PlantLitterNMgN`), which rots into ammonia.
- Algae (M8): the film on the glass (`FAquariaTankState::AlgaeFilmMg`, `AlgaeFilmNMgN`) and floating algae in the water (`FAquariaWaterState::SuspendedAlgaeMg`, `SuspendedAlgaeNMgN`), grown in step 3 alongside the plants. `FAquariaTankSimulator` exposes what the panel and the tank's look read, so they show what the simulation does: `GetAlgaeGrowthFactors` (light, nitrogen, plants), the net growth rates, `GetAlgaeFilmCoverage`, `GetParticleClarityPercent` and `GetAlgaeClarityPercent` (clarity is their product), and `GetLightHoursPerDay`. `FAquariaSimulation::ScrubGlass(TankId)` knocks the film loose (`FAquariaTankSimulator::ScrubGlass`) and returns the mass loosened. The model is in `SIMULATION_MODEL.md` §5.
- Fish health (M9): `FAquariaFishHealth` evaluates a fish's stressors (`EvaluateStressors`, one 0..1 value per `EAquariaStressor`), the ammonia toxicity factor, harassment between species, resilience and the health change, all pure functions that step 1 and the fish panel both call, so the panel says what the simulation does. `FAquariaTankState::Species` is the tank's species table (`FAquariaTankSpecies`: ranges, adult mass and length, group size, aggression), refreshed from content by `FAquariaSimulation::SetSpecies`; `FAquariaTankState::DeadFish` holds the bodies of fish that died, which rot in step 2 until `RemoveDeadFish` takes them out or they are gone. The step report lists `Deaths` and `RottedAway`. The model is in `SIMULATION_MODEL.md` §5.
- pH, KH and CO2 (M10): `FAquariaWaterState` holds the alkalinity (`AlkalinityMgCaCO3`) and the dissolved inorganic carbon (`InorganicCarbonMgCO2`); the pH is derived. `AquariaCarbonate` (in `AquariaCarbonate.h`) holds the chemistry as pure functions: the temperature-dependent constants, `SolvePh`, the free-CO2 share, `InorganicCarbonForPh` (the carbon that holds a pH, used by setups and the save migration), the air equilibrium, `UpdatePh` and `SetKhAndPh`. Each process that moves protons or carbon changes them in its own step (`SIMULATION_MODEL.md` §5, steps 1–4 and 6) and step 7 solves the pH; `ApplyWaterChange` mixes in the source water's and `AddBuffer` doses bicarbonate, each solving the pH again. `FAquariaSimulation::AddTankBuffer(TankId)` refuses an unknown tank. The report adds the alkalinity change and the CO2 respired, fixed and exchanged. The water guidance rates KH (`FAquariaWaterAssessment::Kh`), and it counts toward the chemistry verdict.
- Heat (M12): `FAquariaTankState` holds the room (`FAquariaRoomClimate`, in `AquariaEquipmentState.h`), the heat loss (`HeatLossWPerK`) and the heaters (`FAquariaHeaterState`: the model's values copied at installation from an `FAquariaHeaterSpec`, the setpoint, switch, thermostat state and energy meter). `Step` warms or cools the water last (`SIMULATION_MODEL.md` §5, step 7). `FAquariaTankSimulator` installs, sets, switches and replaces heaters (`InstallHeater`, `SetHeaterSetpoint`, `SetHeaterPowered`, `ReplaceHeater`, with the check `IsUsableHeater`), and answers the panels' questions with the same formulas the step uses: `GetHeatLossWPerK` (from a tank's size), `GetHeatCapacityJPerK`, `GetRoomTemperatureC`, `GetPumpHeatW`, `GetHeatNeededW`, `GetSettlingTemperatureC`, `GetThermalTimeConstantHours` and `IsHeaterCalling`. `FAquariaSimulation` sets a tank's climate (`SetClimate`), gives an old save's tank its setup's heaters (`SetHeaters`, only for a tank marked `bHeatersFromSetup`), and applies the heater actions (`SetTankHeaterSetpoint`, `SetTankHeaterPowered`, `ReplaceTankHeater`), refusing an unknown tank or heater with a warning. The report carries the heaters' energy, the pumps' heat, the heat lost and the time heaters heated.
- `FAquariaSpeciesSimSpec`: what the simulation needs from a species. Body mass scales a fish's ration, waste and respiration; the water ranges drive fish health through the tank's species table (M9).

**World integration (`Aquaria`)**
- `UAquariaSimulationSubsystem`: a tickable world subsystem, created for game and PIE worlds only.
  - Owns the `FAquariaSimulation` and feeds it real frame time.
  - Broadcasts `OnTankStepped` (once per tank, with that tank's step report), `OnTankFed`, `OnTankChanged` and `OnClockChanged`.
  - `PutScapeItem`, `RemoveScapeItem` and `SetScape` change a tank's aquascape (and its plants) and broadcast `OnScapeChanged`, then `OnTankChanged`. `SyncPlants`, `TrimPlant` and `TrimAllPlants` broadcast `OnTankChanged` when they changed something (`SyncPlants` returns how many plants it changed).
  - `SetClimate`, `SetHeaters`, `SetHeaterSetpoint`, `SetHeaterPowered` and `ReplaceHeater` (M12) pass the heat actions on and broadcast `OnTankChanged` when something changed.
  - `ChangeWater`, `CleanFilterMedia` and `ReplaceFilterMedia` (M11) apply maintenance and broadcast `OnTankChanged` when something changed. `AddBuffer` (M10) doses a tank's water and broadcasts it when any was added; it returns the KH added (0 at the limit, `INDEX_NONE` for an unknown tank).
  - Tank state is acquired and released by an owner; a second live owner of the same id is refused. A tank acquired under a temporary session id is marked unsaved (`IsTankSaved`).
  - `CaptureSaveData` and `ApplySaveData` turn the simulation into an `FAquariaSaveData` and back; `OnTankReplaced` tells views that a tank's state was swapped by a load. See *Save and load*.
- `UAquariaSaveSubsystem`: saves and loads a world's simulation in named slots (game and PIE worlds). It uses `AquariaSaveCodec` and `FAquariaSaveMigrator` (the JSON layout and its versions) and `FAquariaSaveStorage` (the files).
- `AAquariaTankActor`: a view of one tank's state. It does not tick.
  - Builds the placeholder glass, water, substrate and stand from its `FAquariaTankSetup`. In the editor it also previews the setup's aquascape with the engine's basic shapes.
  - In BeginPlay it validates the setup, acquires its state (building the starting state if the simulation has none) and starts the fish. In EndPlay it releases the state.
  - The fish school is built from the live state's fish, not from the setup's stocking, so a loaded tank shows the fish it was saved with. When a load replaces the state (`OnTankReplaced`), the school is rebuilt.
  - Heat (M12): each time the tank starts or a save is loaded, it gives the state its setup's room and the heat loss of its size (`SyncClimateWithSetup`), and an old save's state its setup's heater (`TakeHeatersFromSetupIfNeeded`). It draws the installed heater (the live state's first heater, looked up by model id in the setup's `EquipmentCatalog`) as five placeholder cylinders (tube, head and three cable runs), redrawn when a swap or a load changes the model, and adds its two in-water capsules to the fish's obstacles and to the aquascape's placement rules. `CanFitHeater` checks a catalog heater against the water depth, the filter's pipes and the aquascape; `ReplaceHeater` swaps the installed heater for one that fits. `GetItemsCrowdingHeater` names items within 1 cm of the installed heater: placement keeps new items clear, but an older save's item can stand where the setup's heater goes on load. The load logs a warning, and the equipment panel tells the player to move the item.
  - In play it draws the live state's aquascape, one instanced mesh per item definition (created at run time, placeholder shapes and colours), and gives the fish school the items' obstacles with the filter's. `OnScapeChanged` redraws both; the fish school takes new obstacles without restarting (`UAquariaFishSchoolComponent::SetObstacles`), and a fish left inside a new item is pushed out. An item whose definition isn't in the tank's catalog stays in the state and the save but isn't drawn, with a configuration warning (logged once each time the number of such items changes).
  - Editing: `CheckScapeItem` checks a candidate against the placement rules; `PlaceScapeItem` places or moves one (refused unless it passes; a tank that isn't running or a refused id is reported as `NotApplied`, with a reason), `RemoveScapeItem` removes one, and `UndoScape` and `RedoScape` walk an `FAquariaScapeHistory` of the last 100 edits. The history is updated before the change is broadcast, so a listener of `OnScapeChanged` sees it. It is cleared when a load replaces the tank or play stops. Undo and redo first check that the item is still as the edit left it and that its target still passes the placement rules; if the aquascape was changed without the history, they change nothing, clear the history and log a warning.
  - A tank whose state has no aquascape yet (a version 1 save) takes the setup's items once (`SetScape`, planting its plant items at the setup's `InitialPlantFullness`), with a log line. When the tank starts and when a load replaces its state, it syncs its plants with its catalog (`SyncPlants`), so a version 2 save gets its plants.
  - Plants are drawn at their grown size: on `OnTankStepped` and `OnTankChanged` the tank compares each plant's height factor (`AquariaScapePlacement::GetGrowthHeightFactor`: √fullness, quantized to 2%, 0.3–1.25 and below the water surface) with the one drawn, and redraws the aquascape's instances only when one changed (`GetDrawnHeightFactor`). Obstacles, picking and the construction markers keep using the placed size.
  - Construction markers, created at run time in game worlds only (translucent, no shadows, hidden until needed): a ghost of the item in hand, green where it may stand and red where it may not (`ShowScapeGhost`, `HideScapeGhost`), and a slightly larger marker around the selected item (`SetSelectedScapeItem`). `SetHiddenScapeItem` leaves one placed item undrawn while it is being moved. `WorldRayToLocal` turns a world ray (the cursor's) into a tank-local one.
- `UAquariaFilterComponent`: the tank's filter model and its compact placeholder visual: a canister on the stand's shelf, thin intake and return pipes at the back, hoses behind the tank. The filter's state lives in the simulation.
  - The layout's checks run in setup validation. Sizes within 1e-6 cm of a limit pass (`AquariaTankFit::ToleranceCm`): sums of decimal sizes carry floating-point error. Each rejection names the size needed, rounded up to 0.01 cm from 0.4 of that tolerance below the need (`AquariaTankFit::RoundUpForMessage`), so the size as read always passes and floating-point error just above a hundredth doesn't push the name to the next one. Messages print sizes to the nearest 0.000001 cm (`AquariaTankFit::FormatCm`). A rejected size is more than the tolerance short of the need, so at least 0.6 of the tolerance below the size named, more than the printing's rounding of half a millionth: it never reads as the size named (one within half a millionth of passing can read as a size that passes). The stand message also lists the parts of the height it names; for a canister height 0.4 to 0.5 millionth above a hundredth, which prints rounded down, those parts add up to the hundredth below the one named. They reject:
    - a canister narrower than 2 x (3 x 0.8 + 0.5) / 0.75 = about 7.733 cm (the message rounds this up to 7.74), whose pump head can't take the intake and return hoses side by side (`CheckCanisterSize`, `GetMinCanisterAcrossCm`);
    - a canister that doesn't fit the stand: too tall for the shelf, or too wide or deep for the cabinet (`CheckFitsStand`). The messages give the stand height, or the tank width or depth, that would fit it;
    - a tank too narrow for the intake and return runs to stay 0.5 cm apart (`GetMinTankWidthForPipesCm`; 19.46 cm for the slice canister, below the 20 cm minimum tank width, so it never binds for the slice). This is a simplified rule: it takes the strainer as level with the nozzle, so it can ask for up to about 2 cm more than a particular water level needs;
    - a tank with less than 20 cm of water above the substrate, which the intake strainer needs (`GetMinWaterDepthForPipesCm`).
  - Setup validation also rejects an aquascape item in the way of the intake pipe or the return pipe and nozzle (see `AquariaScapePlacement` below). The layout lists each in-water obstacle with the run it belongs to (`FAquariaFilterLayout::ObstacleGroups`).
  - The intake pipe stands to the right of the canister's centre, so the return hose always enters the pump head on the left, clear of the intake hose.
  - Stands taller than 9 cm are drawn as a cabinet with a shelf. Lower stands are drawn as a solid plinth.
- `AquariaHeaterLayout` (M12): where a heater stands, pure functions of the tank's geometry and the heater's size. It stands upright against the left side glass, 12 cm in front of the back glass and 3 cm above the substrate, with its cable up over the rim behind the tank: compact, in the back corner the filter's return already uses. `CheckFits` refuses water too shallow to cover it (its length + 5 cm above the substrate), a tank not deep enough from front to back for its place, and a heater within 1 cm of the filter's pipes. `Compute` gives its parts and its two obstacles (body and cable).
- `AquariaScapePlacement`: the aquascape's placement rules, pure functions tested without a world. `Check` takes a candidate item, settles it on the substrate (its pivot sinks by the definition's sink fraction of its height) and lists every rule it breaks, each with a reason the player can act on ("… would reach the water's surface: it is 12.5 cm too tall here. Make it smaller."):
  - the definition must be in the tank's catalog and the scale within the definition's range;
  - at most 48 items a tank;
  - the item's footprint must stay 0.5 cm inside the glass and its top 0.5 cm under the surface;
  - it must stay 1 cm from the filter's intake and return capsules, measured capsule to capsule;
  - it must stay 1 cm from the heater's capsules (M12; `BlocksHeater`), so the current can spread the heater's warmth;
  - hardscape (rocks, wood, decorations) may not overlap hardscape or plants; plants may overlap plants. Footprints are circles (rounded, upright and cone shapes) or turned rectangles (block and lying shapes), compared with a separating-axis test. Sizes within 1e-6 cm of a limit pass.
  - `GetObstacles` turns items into fish obstacles: up to four capsules along each item's longest side. `GetShapeTransform` places the placeholder shape.
- `FAquariaScapeHistory`: undo and redo of aquascape edits, each the item before and after (an add has no before, a removal no after). Recording an edit clears the redo list.
- `AquariaConstruction`: construction mode's pure helpers, tested without a world. `RayToFloor` finds where a tank-local ray meets the tank's floor: the substrate, or the foot of the glass wall it reaches first; a ray that leaves through the surface, passes over the tank or misses it finds none. `FindItemAlongRay` finds the nearest placed item along a ray (its placeholder shape as a box). `KeepInsideGlass` moves a point so the item's footprint stays 0.5 cm inside the glass (to the nearest grid line inside, with snapping on): items stop at the glass instead of poking through it. `SnapPosition`, `TurnYaw` and `StepScale` give snapped and fine steps: with snapping on, a 1 cm grid, 15 degree turns and 0.1x sizes, each from between grid lines to the next line in the step's direction; off, 0.2 cm nudges, 1 degree turns and 0.02x sizes. Sizes stay within the item's range.
- `UAquariaConstructionComponent`, on the player controller: construction mode in the tank in view (B). Tools: Select, Place (a new item in hand) and Move (a placed one in hand).
  - A new item is taken in hand from the HUD's item panel. Its ghost follows the cursor's ray to the floor, kept inside the glass (so pointing at the foot of the back glass stands it in front of the glass), and is checked against the placement rules as it moves. A click places it through the tank actor (so every change is checked and can be undone), and the next one of the same kind is in hand at once, turned the same way. The arrow keys nudge the item in hand while the cursor stays still, and a click with the cursor unmoved places it where it was nudged; moving the cursor takes it back to the cursor. The panel's nudge buttons are for a placed item only, since reaching them moves the cursor.
  - Leaving construction mode (B, Done, Esc, or the tank stopping) says so, and puts back what is in hand. A load while an item is being moved puts it back as it was saved: its ghost held the state before the load, which placing would have written over the loaded item.
  - The floor is found at any distance along the cursor's ray; items are picked within `MaxReachCm` (50 m).
  - A click with nothing in hand selects the item under the cursor, or clears the selection over open water. The selected item can be turned, sized and nudged (each an edit, refused with the rules' reason if it can't stand so), moved (M: it is hidden where it stands and follows the cursor until a click puts it down; it keeps its last place while the cursor is off the floor) or removed (Delete).
  - Undo and redo (Ctrl+Z, Ctrl+Y) go to the tank's history. Esc steps back: it puts away what is in hand, then clears the selection, then leaves construction mode. G toggles snapping.
  - The component listens to `OnScapeChanged` and `OnTankReplaced`: a selected item that is gone (undone, removed by other means, replaced by a load) is deselected and the ghost is checked again.
  - `OnChanged` tells the HUD to refresh; `OnMessage` carries what the player should read (what a command did, why an item can't stand somewhere).
  - Nudges are tank-relative (left and right along the width, back and front along the depth), not camera-relative.
- `UAquariaFishSchoolComponent` with `FAquariaFishSchoolSim`: the visible fish. This is presentation only.
  - Steering, schooling, height bands, obstacle avoidance and pellet chasing run every frame in tank-local space.
  - Drawn with instanced meshes.
  - Hunger and eating are decided by the simulation; the feed result says which fish eat.
  - Health shows (M9): `SyncWithTank` runs on `OnTankChanged` and matches the school to the state. A living fish's vigor (from its health and stress) slows it and makes it rest more; a fish that died is shown dead (`SetFishDead`): it stops, hands its pellets to other fish, sinks and rolls onto its side, resting on the bottom or on whatever it lands on; a dead fish taken out or rotted away is hidden (`HideFish`). Fish stay in the school's array, because pellets refer to fish by index. A loaded dead fish is put where it would come to rest, at once. The resting height band comes from `AquariaFishBodyPlan::GetRestingHalfHeightCm`, so a dead fish's drawn shape stays in the water and clear of obstacles like a swimming one's.
- `AAquariaCameraPawn` with `FAquariaOrbitCamera`: frames the nearest tank. Orbit, pan and zoom have limits that keep the camera outside the glass and above the floor.
- `AAquariaPlayerController` with `FAquariaInputSet`: Enhanced Input actions and mapping context created in code (no input assets). Commands: feed the focused tank, pause, speed presets, reset view, the debug overlay, a click into the scene (left click: construction mode's click while it is on, otherwise selecting the fish under the cursor), cycle the panels (Tab), hide the UI (H), save (F5), load (F9, two presses) and construction mode (B).
  - Construction mode's keys act only while it is on: `[` or `,` and `]` or `.` turn, `-` and `=` (or the keypad's) size, the arrow keys nudge, M moves, Delete or Backspace removes, Ctrl+Z undoes, Ctrl+Y redoes, Esc steps back and G toggles snapping. Ctrl+Z and Ctrl+Y are chords on a held Ctrl action. In PIE, Esc also stops play (the editor's binding); in a packaged game it is construction's alone.
  - Entering construction mode shows the UI if it was hidden and closes an open detail panel, so the construction panels show.
  - Picking deprojects the cursor and asks the fish school for the nearest fish along the ray (`UAquariaFishSchoolComponent::FindFishAlongWorldRay`, which works in tank-local space), up to `MaxPickDistanceCm`.
- `AAquariaHUD` (derived from `AAquariaDebugHUD`): hosts the Slate UI and owns what it shows.
  - Builds an `FAquariaHudState` from the simulation and pushes it to the widget. It rebuilds only when a simulation event (step, feeding, maintenance, clock) has marked the UI out of date, at most every `RefreshIntervalSeconds` (0.25 s real time), so a fast simulation never rebuilds widgets every frame.
  - Records each tank's recent water readings (`FAquariaWaterHistory`) for trends and sparklines. Presentation only, never saved.
  - Carries out the panels' actions: water changes, media cleaning, trimming, scrubbing the glass, taking out dead fish and the heater's setpoint and switch go to the subsystem; a heater swap goes to the tank actor (M12), which checks that it fits; feeding, pause, speed and construction go through the player controller and its construction component, as their keys do; save and load go to the save subsystem. Each action's result is shown in a feedback line.
  - Listens to the construction component: its `OnChanged` marks the UI out of date (so a moving ghost refreshes the panels at most every 0.25 s), and its messages are shown as feedback. A construction click on the HUD refreshes at once.
  - The M2 debug overlay is still there behind F3, hidden by default.
- View builders, pure functions tested without a world: `FAquariaWaterView` (each reading's value, target, band, trend, cause and suggested action), `FAquariaFiltrationView` (each filter's status, flow, turnover, power, media condition and cleaning choices with their consequences, and what the filter is doing to the water per day), `FAquariaFishView` (the fish list, living then dead; one fish's identity, condition (health, stress and its causes, from `FAquariaFishHealth`; for a dead fish when and of what it died and how much is left to rot), needs, profile, care notes and suggestions; the tank's compatibility (shared temperature and pH ranges, groups, temperament and size, swimming zones); and the fish chip's summary with the dead-fish advice), `FAquariaPlantsView` (M7: the light's schedule, each plant's size, status, rate and what holds it back, which can be trimmed, and how plants change the water; built from the simulation's own growth factors), `FAquariaAlgaeView` (M8: the glass's coverage, floating algae, the growth rate with its doubling time, what feeds the algae and what holds them back, whether a scrub is offered, and advice; built from the simulation's own algae factors) and `FAquariaConstructionView` (construction mode: the catalog's items by category with their sizes and plant zones, the item in hand or selected with its size, scale, turn, position and whether it may stand there with the rules' reasons, what the player can do now, the item count against the limit, snapping and which commands apply). `FAquariaEquipmentView` (M12: the room, the water and how slowly it follows, what holding the setpoint takes in watts, duty and kWh a day, each heater's card with its status, setting, power and the swaps the catalog offers with what each would do here, and warnings for a heater switched off, too weak, set outside the fish's range or crowded by an aquascape item, a room too warm, or no heater; `AquariaEquipmentView::ExplainTemperature` also gives the water panel's temperature explanation and advice). `AquariaUIFormat` holds the shared number, band and trend formatting.
- `SAquariaHud`: the Slate widget. A status strip (top left: water, filter, fish and plant chips, algae and heater chips shown only when they need attention, the clock and the light), a toolbar (bottom), one detail panel at a time (right, closed by default so the aquarium stays dominant: water, filtration, equipment, fish, plants or algae; Tab cycles them) and a feedback line. The plants panel lists each plant with its size, status, detail and a Trim button, with Trim all above. The algae panel (M8) shows a summary, the advice, a Scrub glass button, the glass, floating algae and growth readings, what drives the algae, and how the player's tools act on them. The fish panel (M9) opens with a card of advice and a Remove dead fish button while dead fish are in the tank; a fish's detail shows its condition (health, stress and what stresses it), its needs and what to do; the list counts the living and the dead; a Tank mates card rates how the species suit each other. The fish chip reads "Fish 19 · 1 dead" or "Fish 20 · 2 need care", and a death is announced in the feedback line with its cause. The equipment panel (M12, toolbar button Equipment, after Filtration in the panel cycle) shows the room and the water, the warnings, each heater's card (status, setting, power, Turn down and Turn up by 0.5 °C, Switch off with confirmation or Switch on, and the other heaters it can be swapped for, those that do not fit disabled with the reason) and what keeping the water warm takes; a Heater chip appears in the status strip only while the heater needs attention. Panels are as tall as their content, up to the space above the toolbar, then scroll.
  - In construction mode: the item panel on the left (item cards by category, each with a colour swatch, name, size and plant zone; a card takes one in hand, and the card of the item in hand puts it away), the construction panel on the right (what to do now; the subject's name, kind, "Fits here", "Can't stand here" with each reason, or "Placed"; its facts; nudge buttons; its description; the item count and snapping), and the construction toolbar in place of the toolbar (Done, Undo, Redo, Turn left and right, Smaller, Larger, Move, Remove, Snap, Cancel). Buttons that can't act now are disabled. A detail panel opened in construction mode takes the right side until it is closed.
  - Every click becomes an `FAquariaHudAction` routed through `HandleAction`. Destructive actions (tap-water rinse, replacing media) arm on the first click and need a second click 0.4 to 5 s later (`FAquariaConfirmGate`), so a double-click never confirms.
  - Each part (status strip, toolbar, detail or construction panel, item panel) has two signatures: its structure (layout, colours, and each button's action, highlight, enabled state and tooltip) and its texts. When only texts or trend lines change (the clock, readings, rates), they are written into the widgets already shown, which keeps hover, tooltips, scrolling and a click in progress. Any other change rebuilds the part, except while a mouse button is held on the HUD: the rebuild then waits for the release, so a refresh never swallows a click.
  - Bands show a word and a symbol as well as a colour. Buttons don't take keyboard focus, so Space, Tab and F stay with the game's keys; clicks on the panels don't fall through to fish picking.
- `AquariaDebugText`: the overlay's text, rebuilt on simulation events; each frame only draws the cached lines.
- `AAquariaTankActor` draws algae (M8): the side glass is tinted green by the film's coverage, the back panel darkens, and the water surface turns green with floating algae. Both values are quantized to 2% and updated on `OnTankChanged`, `OnTankStepped` and loads, never per frame (`GetDrawnGlassAlgae`, `GetDrawnGreenWater`). The tints are unverified on screen: this machine cannot render.
- `AAquariaGameMode`: sets the camera pawn, the controller and `AAquariaHUD`.

**Content**
- `UAquariaSpeciesDefinition`, `UAquariaFilterModelDefinition` and `UAquariaScapeItemDefinition`: primary data assets, each with `Validate()`. A scape item defines its category (rock, driftwood, plant, decoration), shape, base size, how far it sinks into the substrate, its scale range, a placeholder colour, and for plants the zone it suits (foreground, midground, background).
- `UAquariaScapeCatalog`: the items a tank offers, in the order construction mode lists them. A scape item also defines its tannins (M11): how much a new item at scale 1 holds and the share it releases per day. `FillTannins` gives a placed item its tannins for its size.
- `UAquariaFilterMediaDefinition` (M11): one filter medium. It holds a name, description and care notes, and its simulation values (`FAquariaMediaSlotSpec`: process, capture efficiency, capacities, chemical target and efficiency) under a stable `media.*` id. `UAquariaFilterMediaCatalog` lists the media a tank offers. A filter model's slots start with copies of the specs of the media they name. The filtration panel offers, for each slot, the catalog's other media of the slot's process (`AquariaFilterView::GetSwaps`), and the HUD swaps only to those. The HUD's Replace puts in fresh media with the catalog's current values when the catalog has the slot's medium, so content changes reach replaced media; otherwise it keeps the slot's saved values. The water panel takes the catalog too, to name media and to suggest the ones the tank offers (`FAquariaWaterViewInput::MediaCatalog`). Without one, it names the media in the slots from their ids and suggests none.
- `FAquariaTankSetup`: stored on the tank actor. It names the tank's aquascape catalog and its starting aquascape (`Scape`, items by definition with position, yaw and scale). Setup validation checks every starting item against the placement rules and refuses items not in the catalog. The setup also names its media catalog (M11; a warning without one, an error for a broken one, a warning for a filter medium the catalog lacks) and `InitialTanninFraction`, the share of a new item's tannins the starting aquascape still holds (the slice's driftwood was soaked).
- `UAquariaEquipmentDefinition` (M12): one piece of equipment the player can install or swap in, with a name, description, care notes and the tank volumes it suits. `UAquariaHeaterDefinition` adds the heater's simulation values (`FAquariaHeaterSpec`: power, dial, switching band), its default setpoint and its size. `UAquariaEquipmentCatalog` lists the equipment a tank offers. The tank setup names its starting heater (`HeaterModel`, `HeaterSetpointC`), its room (`Room`) and its `EquipmentCatalog`; setup validation checks the room, the heater's dial, fit and power against the coldest hour, the tank volume it suits, and the stocked species' temperature ranges.
- The source of truth is `Data/species.json`, `Data/equipment.json` (M12), `Data/filter_media.json` (M11), `Data/filter_models.json`, `Data/scape_items.json` and `Data/tank_setup.json`. A filter model's `media_slots` name media ids; the import checks each one exists and copies its spec into the model.
- `Scripts/Editor/ImportContent.py` applies them. It is idempotent: unchanged data leaves assets and the map untouched, and the tank keeps its `TankId`.
- Validation rules live in one place:
  - The import checks only the shape of the JSON first: known and required fields, value types, ids and references. It lists every problem at once.
  - Value ranges are checked only by the C++ `Validate()` functions. The import runs them through the editor's data validation before saving anything.
  - Nothing is written unless every stage succeeds.
- `Scripts/RunEditorScript.ps1` exits 1 unless the script's OK line is in this run's log and no Python error was logged.

### Data flow
1. `ImportContent.py` writes the data assets and the startup map's tank setup from `Data/*.json`.
2. `AAquariaTankActor::BeginPlay` validates the setup and acquires the tank's state from the subsystem by `TankId`. The starting state comes from `AquariaTankSetup::BuildInitialState`, with every child id derived from the `TankId`. The actor then draws the state's aquascape and starts the fish with its obstacles.
3. Each frame, the subsystem advances the clock. Whole fixed steps run on every tank, followed by one `OnTankStepped(TankId, report)` broadcast per tank, carrying that tank's report for the frame.
4. The HUD marks its UI out of date on those events (and on `OnTankChanged`, `OnTankFed` and `OnClockChanged`), records a water sample on steps and maintenance (at most one per 10 game minutes), and rebuilds the widget's state on its next refresh tick. The tank actor passes each `OnTankFed` result to its fish school, which shows the fish that ate chasing pellets.
5. A panel action calls back into the HUD, which calls the subsystem (water change, media cleaning) or the controller (feed, pause, speed). The subsystem's event marks the UI out of date again, so the panel shows the result.
6. Saving captures every saved tank and the clock into an `FAquariaSaveData`, which the codec writes as JSON. Loading reads, upgrades and checks a save, then `ApplySaveData` replaces the tanks' states and the clock, and broadcasts `OnTankReplaced`, `OnTankChanged` and `OnClockChanged`; the tank actors rebuild their fish and aquascape, and the HUD refreshes.
7. An aquascape edit goes through the tank actor, which checks it, calls the subsystem and records it for undo. The subsystem's `OnScapeChanged` makes the actor redraw the items and hand the fish their new obstacles.
8. In construction mode, a key or a HUD button reaches the controller's construction component, which edits through the tank actor (7). The component's `OnChanged` marks the HUD out of date, and the HUD builds `FAquariaConstructionView` from the component and the tank at its next refresh.

### Save and load
- **Where.** `Saved/SaveGames/Aquaria/` (`FAquariaSaveStorage::GetDefaultDirectory`). There is one slot for now, `quick`, used by F5, F9 and the toolbar. Slot names are 1–32 letters, digits, `_` or `-`, and never a name Windows reserves for a device (CON, PRN, AUX, NUL, COM1–9, LPT1–9), so they are always safe file names. A packaged game keeps `Saved` beside the game unless it runs as installed or with `-SaveToUserDir`; packaging (Phase 6) decides which.
- **Files of a slot.**
  - `<slot>.json`: the latest save.
  - `<slot>.backup.json`: the save before it.
  - `<slot>.damaged.json`: a file that could not be read when a new save would have replaced it, kept for diagnosis.
  - `<slot>.newer.json`: a save made by a newer version of the game, kept for that version.
  - A file kept apart never overwrites another: later ones are `<slot>.damaged-2.json`, `<slot>.newer-2.json` and so on.
- **Writing.** Saving never deletes a file this game can't read.
  - A world with no running tank isn't saved: an empty save would push the last real save into the backup.
  - The game decodes the text it is about to write as a load would, and refuses to save a state it could not load again. The previous save is then unchanged.
  - The new save is written to `<slot>.json.tmp` and read back, and nothing is replaced unless it matches exactly.
  - If the previous latest save can be loaded, it becomes the backup. The backup it replaces is overwritten only if it can be loaded too; otherwise it is kept apart. The old backup is renamed aside first and put back if the move fails, since the engine's replacing move deletes the destination before renaming.
  - If the previous latest save can't be loaded (damaged, or from a newer game), it is kept apart and the backup (the last good save) stays.
  - Only then does the new file take the latest save's place.
- **Format.** JSON written field by field with snake_case keys (`AquariaSaveCodec`), never by reflection, so renaming a C++ member never silently changes the file.
  - Root: `format` (`"aquaria.save"`), `schema_version`, `saved_at_utc` (ISO 8601), `game_version`, `map`, `clock` (`time_scale`, `paused`, `accumulated_seconds`) and `tanks`.
  - Each tank: its id, simulation time, invalid-value correction count, `water`, the nitrogen `ledger`, `fish` and `filters`, each filter with its `media`, then `scape_from_setup` and `scape`, each item with `item_id`, `definition_id`, `position_cm` (a list of three numbers), `yaw_deg` and `scale`, then `plants` (each with `item_id`, `full_dry_mass_mg`, `dry_mass_mg`, `nitrogen_mg_n`, `planted_at_sim_seconds` and its `spec`), `plant_litter_mg` and `plant_litter_n_mg_n`, then `algae_film_mg` and `algae_film_n_mg_n` (M8). The water carries `suspended_algae_mg` and `suspended_algae_n_mg_n` (M8), `alkalinity_mg_caco3` and `inorganic_carbon_mg_co2` (M10) beside its `ph`, which is saved as the simulation last solved it, and `dissolved_organics_mg` (M11). Each medium carries `capture_efficiency`, `chemical_target` (a word: `none`, `dissolved_organics` or `ammonia`), `chemical_efficiency` and `chemical_load` (M11) beside its capacities. Each aquascape item carries `tannin_remaining_mg` and `tannin_release_per_day` (M11). The ledger carries `added_with_plants_mg_n`, `removed_with_plants_mg_n` and `removed_by_trimming_mg_n`, and `added_by_dead_fish_mg_n` and `removed_with_dead_fish_mg_n` (M9). Each fish carries `stress`, `health` and `harm_cause` (a cause word, as below); after the fish come `dead_fish` (each with `fish_id`, `species_id`, `body_mass_g`, `remaining_mg`, `nitrogen_mg_n`, `died_at_sim_seconds` and `cause`, a word: `none`, `ammonia`, `nitrite`, `nitrate`, `oxygen`, `temperature`, `ph`, `hunger`, `group` or `tankmates`) and `species` (each with `species_id`, `adult_body_mass_g`, `temperature_c` and `ph` ranges (`min`, `max`, `preferred`), `social_group_minimum`, `adult_length_cm` and `aggression`) (M9). Then come `room` (`mean_temperature_c`, `daily_swing_c`, `warmest_hour`), `heat_loss_w_per_k`, `heaters_from_setup` and `heaters`, each with `heater_id`, `model_id`, `power_w`, `min_setpoint_c`, `max_setpoint_c`, `thermostat_band_c`, `setpoint_c`, `powered`, `heating`, `energy_used_wh` and `installed_at_sim_seconds` (M12).
  - Numbers are written with 17 significant digits, so a save read back is the exact same state with the same future (`Aquaria.Save.Codec.RoundTripIsExact` simulates 12 more hours from both). Ids are lowercase hyphenated GUIDs. The filtration process is a word (`mechanical`, `biological`, `chemical`). A filter's tank id isn't stored: it is the tank it is saved in.
- **Reading is strict.** Every field must be there with the right type, ids must parse, each tank must pass `AquariaStateValidation::ValidateTank`, and ids must be unique across the whole save. Every problem is reported with its place: shape problems by their path in the file (`tanks[0].water.ph: is missing.`), value problems by their tank, part and value (`tanks[0]: Tank 1a2b3c4d, water: Ph must be within 0..14 (is 15)`). An id too long for an engine name (1024 characters or more) is refused before it becomes one. NaN and infinite values, which the engine's JSON reader accepts, are refused by the validation. Unknown fields are ignored, so a note added by hand doesn't break a save.
- **Versions.** `AquariaSave::CurrentSchemaVersion` is 8. The step from 1 to 2 gives each tank an empty aquascape marked `scape_from_setup`, so a version 1 tank takes its setup's aquascape when it runs. The step from 2 to 3 gives each tank no plants, no plant litter and the three plant ledger entries at 0; the tank then plants its plant items when it takes the state (`SyncPlants`). The step from 3 to 4 gives each tank clean glass and no floating algae. The step from 4 to 5 gives every fish full health, no stress and no harm cause, each tank no dead fish and an empty species table, and the two dead-fish ledger entries at 0; the tank actor fills the species table from content when it takes the state. The step from 5 to 6 gives every tank's water a KH of `AquariaSave::MigratedKhDkh` (1 dKH, the slice's soft water) and the dissolved carbon that holds its saved pH at that KH (none if the pH is out of that water's reach), so the water is as it was saved until the simulation moves it. The step from 6 to 7 (M11) gives the water no dissolved organics and every item no tannins. Every medium gets `AquariaSave::MigratedCaptureEfficiency` (0.6, the one value mechanical media had before), target `none`, efficiency 0 and no load, so its media behave as they did. One thing differs: decay now adds dissolved organics, which the inert medium does not take up, so a version 6 tank's water tints slightly until carbon goes in or water changes and breakdown hold the organics down. Its chemical slot holds an inert medium, which the filtration panel offers to replace with fresh carbon. The step from 7 to 8 (M12) gives each tank a room as warm as its water that does not swing, no heat loss (so its temperature stays fixed until its tank sets one) and no heaters, marked `heaters_from_setup`: the tank that takes it installs its setup's heater, installed at the tank's current game time with a new energy meter. `FAquariaSaveMigrator` upgrades an older save one version at a time, on its JSON, before it is read; each step run is listed in the load notes. A save from a newer game is refused, never guessed at. To change the layout: raise the version, add the step from the previous version to `FAquariaSaveMigrator::MakeDefault`, and add a test that loads a file in the old layout. `Validate` checks that there is one step for each version.
- **Loading.** The latest save is read; if it can't be used (unreadable, invalid or from a newer game), the backup is loaded instead and the player is told which of these it was. `ApplySaveData` checks the whole save against this world first and changes nothing unless all of it is valid. It replaces state in place, without reloading the level:
  - A tank in the save and in the world has its state replaced (`FAquariaSimulation::ReplaceTank`). Its actor rebuilds the fish school from the loaded fish: pellets in the water vanish and the fish start from new positions, and dead fish lie where they would have come to rest (M9).
  - A tank in the save but not in the world (a sublevel not loaded, or a tank since removed from the map) is registered and simulated, so a tank with that id finds its state when it appears. It stays in later saves.
  - A tank in the world but not in the save keeps its current state, and the load notes say so.
  - A tank running under a temporary id (see *Identity rules*) is never saved, and a save naming that id is refused.
  - The clock's speed, pause and step remainder are restored; the remainder is kept below one step.
  - Events: `OnTankReplaced` and `OnTankChanged` for each loaded tank, then `OnClockChanged`. The HUD starts the water history of each replaced tank again and drops a selected fish that is no longer there.
  - A save made in another map loads by tank id, with a note.
- **Not saved.** Presentation, rebuilt on load: fish positions and pellets, the camera, the UI (panel, selection, feedback), the water history and step reports. The tank's geometry, setup, filter model, aquascape catalog and media catalog come from the level and the data assets; the aquascape itself is saved. An item whose definition the catalog no longer has is kept in the save but not drawn. A filter's model values are copied into its state at installation and saved with it, so changing a filter model's data later doesn't change a saved filter. A medium's values are likewise copied when it goes in (M11): changing `Data/filter_media.json` changes new and replaced media only. So are a heater's (M12): changing `Data/equipment.json` changes newly installed and swapped heaters only. The room and the heat loss are saved, but a tank in the world replaces them with its setup's room and the heat loss of its size each time it starts or loads, so they follow the level and the tuning.
- **For the player.**
  - F5 or the toolbar's Save button saves.
  - A save on disk that this session neither made nor loaded holds progress the session hasn't seen, so the first save asks, and a second request 0.4 to 5 s later saves; the old save stays as the backup. `UAquariaSaveSubsystem::IsSlotFromThisSession` tracks this per world.
  - F9 asks first and loads on a second press 0.4 to 5 s later (a key bounce doesn't confirm); the toolbar's Load button takes two clicks the same way.
  - Nothing loads by itself: when the HUD starts with a save on disk, it offers it ("A saved aquarium from Day 2, 05:30 is available: Load (F9).").
  - What saving and loading say is shown even in showcase mode (H), where other feedback stays hidden, so a question like F9's is never asked invisibly.
- **Logs.** A save or load that works logs at Log level. A save refused because no tank runs, a failed load, and a load from the backup are Warnings. A save refused as invalid, or failed on disk, is an Error.

### Identity rules
- `TankId` is saved with the actor, and also in copy-paste text. It isn't an editable property: the Details panel doesn't show it, "Reset to Blueprint Default" doesn't touch it, and code and editor scripts read it with `GetTankId()` (`get_tank_id()` in Python). It isn't transacted, so undo never brings back an old id. Undoing a delete brings the same tank object back, with its id.
- Templates never carry an id: a class default, a Blueprint's default object or a Child Actor Component's template has none, so instances made from them can't share one.
- The startup tank's id is the `tank_id` in `Data/tank_setup.json`. The import pins it with `AssignTankIdFromData`, which only works in editor worlds and is refused if another tank in that world uses the id.
- New tanks get a new id, whether they are placed, spawned or pasted. That includes a tank spawned with a live tank as its template (`FActorSpawnParameters::Template`), which copies the template's properties, id included.
- A copy is a different tank and gets a new id. This covers copy-paste, Ctrl+D, Alt-drag, and any duplication other than PIE, including a duplicated level.
- A moved tank keeps its id. Cut-paste and Move to Level delete the tank and then paste it back.
  - The editor remembers the ids it deleted this session. It skips an id that another tank in the world still uses, as after Blueprint reinstancing, and the id of a child-actor tank, which is never pasted and gets a new id each time it is spawned.
  - The first paste of a remembered id keeps it, unless a live tank in the destination world already uses it. Later pastes are copies.
  - Undo keeps the list in step. Undoing a delete takes the id off the list again. Undoing the paste of a moved tank puts the id back, so the next paste still moves it. Blueprint tanks reach this through the editor's annotated undo, which the tests cover too.
  - A deletion that is never saved doesn't free the id: the level's file still holds the tank. So the editor lists, for each id, the levels whose files may still hold a tank with it: every level a tank with the id was deleted from since (by a cut, by moving it away, or by undoing its paste). The list is kept by id, so it follows a tank through Blueprint reinstancing, stays when a release is refused or forgotten, and is found again by a tank loaded from one of those files.
  - A listed level stops counting once the deletion reaches its file: when the user saves the level's package without the tank (or, with one file per actor, when saving is about to delete the tank's own file; see the limitation below). Only real saves of that package count: not autosaves, cooking or other procedural saves, a copy saved into another file, or marking the level unchanged. A level saved after the cut and changed again later still counts as saved for the cut, since its file no longer holds the tank. A level saved while it holds a tank with the id (one loaded again from its file, below) keeps counting, since its file still holds that tank. Only a tank in the listed package counts: with one file per actor, a tank pasted back into the same level gets a package of its own, so it doesn't keep the deleted tank's file. A tank deleted from a package of its own that was never written isn't listed at all: no file holds it there, and saving the level drops such a package without a save or deletion event, so nothing would settle it. A level's own package is listed even before its first save.
  - A listed level that leaves the editor first (its map closes, or the Levels panel removes it from its world) still holds the tank on disk. So does one that a reload of its package replaces (a revision-control revert, or the Content Browser's Reload); it counts as lost from when the reload starts: a reloaded sublevel is marked replaced before the new one loads, and reloading or reverting the open map closes the map first. Either way the level is lost, the id is forgotten, and a later paste of the tank's text makes a copy. So does the paste after any later cut of a tank with the id, until that file is loaded again (below). A level that goes without being seen leaving counts the same once it is unloaded.
  - Loading a level file that holds a tank with a remembered id forgets the id too, since that file may have been restored after the cut was saved (a revision-control revert, for example). If that level was lost, the loaded level takes its place: cut the tank there and save the level, and the tank moves again (unless another of its levels was lost); the level leaving unsaved loses it again. The loaded level counts only while it is in an editor world: a level loaded only as an asset (the local side of a diff, changelist validation, a script) stays lost, since the editor would not see it leave. Only lost levels of that file's package take the loaded level as their place. A revision-control diff loads an old revision of a level into a package of its own, so it does neither.
  - Hiding a sublevel is not leaving: the editor keeps a hidden level in its world, so a cut from it stands.
  - When a cut or Move to Level spans several levels, the editor passes the tanks through a transient buffer level: it deletes them, pastes them into the buffer, copies them from there and deletes them again. The buffer is never saved, so it is never listed: the release keeps the tank's original levels. A Move to Level within one level is a plain cut and paste.
- How the paste is handled: the editor's paste (`UUnrealEdEngine::PasteActors`) calls `PostEditImport` twice for each pasted actor, then `PostDuplicate`.
  - The first call decides, and the tank records the decision in `MovedTankId`. That member isn't a property, so no copy carries it.
  - The later calls keep the decision.
  - The double call was found by `Aquaria.World.TankIdentityInTheEditor`, which drives the editor's own copy, cut, paste, duplicate, undo and saves (also an autosave and a save into another file), its own level operations (adding a sublevel, hiding it, removing it, loading it again) and its diff loader. A hand-written call sequence had hidden it. The test also reloads a sublevel's package in place, running on its own world the steps the editor's revert and Reload take (`UPackageTools::ReloadPackages` takes them only for the editor's own world), and loads a level file only as an asset.
- A PIE duplicate keeps the id, because the PIE world runs the same tank.
- A tank spawned by a Child Actor Component gets a new id each time it is spawned (when its parent is built, loaded or played), so its state can't be kept from one session to the next. Validation warns about it; place tanks in the level directly.
- Data validation (`IsDataValid`) reports a tank with no id, or one whose id another tank in the world also uses.
- If two tanks in one world still share an id at play time, the second runs under a temporary id for that session and logs an error. It is not saved, and a load can't write into it.
- Filter, media-slot, starting-fish and starting aquascape item ids are derived from the `TankId`, never from array positions alone. A heater's id is derived from the `TankId` too (`AquariaTankSetup::MakeHeaterId`), and a swap keeps it (M12). A media slot's id comes from its medium, a fish's from its species and a setup aquascape item's from its definition (`scape/<id>`), each with an ordinal among the slots, fish or items of the same name. So reordering a filter model's slots or a tank's stocking keeps the ids, and so does adding or reordering starting items of other definitions; two starting items of one definition swap ids if their places in the list are swapped. Items the player places get a new random id from the code that places them (construction mode, `FGuid::NewGuid`); the simulation refuses a new item whose id anything in it already uses, since every id in a save must be unique.
- **Still open: a save identity beyond `TankId`.** M4 matches saved tanks to the world by `TankId` alone. These cases need more, such as a per-instance qualifier:
  - Every Level Instance of a level that holds a tank loads the same `TankId`. The first instance gets the saved state; the others run under temporary ids and aren't saved.
  - World Partition cooking duplicates actors; check that cooked tanks keep their ids. The startup map isn't a World Partition map.
  - Every tank spawned by a Child Actor Component (see above). Its id changes each session, so its saved state never finds it again: a load registers that state as a tank with no actor, which stays in later saves.
  - A tank cut from map A and pasted into map B keeps its id. If A is then closed without saving, A's file and B hold the same id. `IsDataValid` checks one world at a time, so it can't see this. (If A is closed unsaved before the paste, the paste makes a copy.)
  - The transient buffer level is tested through the editor's own Cut of a selection that spans two levels (`Aquaria.World.TankIdentityInTheEditor`); Move to Level itself isn't driven, but it uses the same copy and delete.
  - With one file per actor (World Partition), a saved deletion reaches the tank's own file by deleting it. The tests cover that path by giving tanks packages of their own (`SetPackageExternal`), saving those into their own files with the editor's SavePackage command, and doing what saving the level does to a deleted tank's file: broadcasting the deletion event, then deleting the file. The editor's own save of a one-file-per-actor level isn't driven. The editor reports the file as deleted before it deletes it, and the deletion can still fail (source control can't open the file for delete, or the user declines to delete a read-only file): the level has then stopped counting while its file still holds the tank, so a paste keeps the id.
  - A file reverted while its map is closed isn't seen until the map is loaded again. A paste made before that still moves the tank, and the reverted file holds it too.
  - The typed-elements paste path (`TypedElements.EnableElementsCopyAndPaste`, off by default) isn't covered by the tests.

### What ticks
- The simulation subsystem, only while tanks exist.
- Each fish school component, only while its tank runs.
- The construction component, only while an item is in hand (it follows the cursor, and does nothing when the cursor hasn't moved).
- The camera pawn, for smoothing.
- The player controller, for the engine's input processing (also while paused).

Everything else reacts to events. The HUD doesn't tick: a timer checks every 0.25 s whether an event marked it out of date, and the widget has one short active timer only while a destructive action waits for confirmation. The debug overlay is drawn by the viewport each frame from cached lines.
