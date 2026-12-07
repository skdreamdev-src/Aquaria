# AQUARIA — Simulation Model

Status: **M10** (simulation core M1; plants M7; algae M8; fish health M9; pH, KH and CO2 M10). Code lives in `Source/AquariaSim/`. Tests are in `Source/AquariaSim/Private/Tests/`.

The model is a deliberately simplified, explainable ecosystem. It is tuned for clear cause and effect, not laboratory accuracy. Values marked *placeholder* are balancing numbers, not husbandry advice. All of them live in one struct, `FAquariaSimTuning` ([AquariaSimTuning.h](../Source/AquariaSim/Public/AquariaSimTuning.h)).

---

## 1. Principles
- **Deterministic and frame-rate independent.** `FAquariaTankSimulator::Step()` is a pure function of state, tuning and step size. `FAquariaSimClock` turns real frame time into whole fixed steps.
- **Simulation is separate from presentation.** `AquariaSim` has no actors, rendering or UI. The game module reads its state and reports.
- **Mass-balanced nitrogen.** Every nitrogen flow is a transfer between pools, or is recorded in a ledger as entering or leaving the system.
- **No invalid state.** Processes cannot remove more than is present. A final validation pass corrects anything negative or non-finite, logs it, and records it (tests require zero corrections).
- **Explainable.** Each step returns an `FAquariaStepReport` (ammonia from fish, from decay, ammonia/nitrite oxidized, solids captured, oxygen used/exchanged, plant growth, uptake, oxygen and shed leaves, fish deaths and ammonia from rotting bodies, the alkalinity change and CO2 respired, fixed and exchanged) so the UI can say *why* a value changed.

## 2. Internal basis and units
| Quantity | Internal unit | Notes |
|---|---|---|
| Time | seconds of game time | Rates name their unit (`..._PerDay`, `..._PerHour`) |
| Volume / flow | L, L/h | |
| Ammonia, nitrite, nitrate | **mg of nitrogen (mg N)**, total in tank | Concentrations are mg N/L internally |
| Organic nitrogen in particulates | mg N | Bound to the degradable fraction |
| Dissolved oxygen | mg O2, total in tank | |
| Particulates (solids) | mg dry mass | Split into *degradable* and *inert* |
| Plants, plant litter | mg dry mass | Each plant also holds its nitrogen (mg N) |
| Light | light level, 0..3 (1 = a light suited to a planted tank of the slice's size) | The sum of the lit lights' intensities (M13), see §4 |
| Airflow | L/h of air (M13) | Air turnovers per hour = airflow ÷ volume |
| Fish stress, health | 0..1 | Stress 0 calm .. 1; health 1 full .. 0 dead (M9) |
| Alkalinity (KH) | **mg as CaCO3**, total in tank (M10) | Shown in dKH: mg/L ÷ 17.848 |
| Dissolved inorganic carbon | **mg as CO2**, total in tank (M10) | CO2 + bicarbonate + carbonate, each counted as the CO2 it holds |
| pH | derived (M10) | Solved from alkalinity, inorganic carbon and temperature at the end of each step (§5.1) |
| Temperature | °C | Water and room (M12) |
| Heat | W (J/s); energy in Wh | Heat loss in W/K, heat capacity in J/K (M12) |

**Why nitrogen mass:** ammonia → nitrite → nitrate is then exactly 1:1, so mass balance is exact and testable. Compound units are for display only ([AquariaSimUnits.h](../Source/AquariaSim/Public/AquariaSimUnits.h)):
- Total ammonia (NH3 + NH4+) is shown **as NH3**: × 1.2159.
- Nitrite as NO2: × 3.2845.
- Nitrate as NO3: × 4.4266.

These factors come from molar masses. The ammonia display basis is a one-line change.

**Carbonate basis (M10):** alkalinity is kept as mg CaCO3 (1 meq = 50.04 mg), the unit test kits and hobby literature use, and carbon as mg CO2, the gas fish breathe out and plants take up. Converting between nitrogen and protons is then one constant: 1 mg N carries 1 meq per 14.007 mg, which is `AlkalinityPerNitrogen` = 3.573 mg CaCO3.

## 3. State
- **`FAquariaTankState`:**
  - Stable `TankId`, water, fish, filters, nitrogen ledger and simulated time.
  - A diagnostic counter of invalid-value corrections.
  - Lights and air pumps (M13): `Lights` (`FAquariaLightState`: model, power and intensity copied when installed, the timer's `OnHour` and `OffHour`, the switch and an energy meter) and `AirPumps` (`FAquariaAirPumpState`: model, power and airflow, the mode (`Off`, `Always`, `LightsOff`), whether it ran in the last step, and an energy meter). `bLightsFromSetup` and `bAirPumpsFromSetup` mark a state loaded from a version 8 save, whose tank then installs its setup's equipment.
  - Automatic feeders (M15): `Feeders` (`FAquariaFeederState`: model, the hopper's capacity, the portion range and the most feedings a day, copied when installed; the food in the hopper, the portion, the feeding hours (0..24, rising, at least `MinFeedingGapHours` (1 h) apart, also around midnight, at most the model's number), the switch, and a record of feedings given and missed and food dropped). `bFeedersFromSetup` marks a state loaded from a version 10 save, whose tank then installs its setup's feeder. Feeders share one id space with the tank's other equipment.
  - Wear (M16): a filter's own pump (`PumpLifeHours`, `PumpCondition`), each heater and air pump (`LifeHours`, `Condition`) and each feeder's drum (`LifeFeedings`, `Condition`) hold their model's life, copied when installed, and a condition from 1 (new) to 0 (failed, `HasFailed`, `HasPumpFailed`). A life of 0 means the part does not wear: a sponge filter has no pump of its own (its air pump wears instead), and lights do not wear. `bLivesFromModels` marks a state loaded from a version 11 save, whose tank then takes each part's life from its model (§7.9).
  - Care (M17): `Care` (`FAquariaCareTally`) is the tally of the game day in progress: its day number, the game time sampled, the time-weighted sums of the water and fish scores and the fish that died (§7.10).
- **`FAquariaEconomyState`** (M17, one per game, held by the host beside the tanks): the funds (coins), the reputation (0–100), the last finished days (`FAquariaCareDay`) and the last transactions (`FAquariaTransaction`).
  - Heat (M12): the room (`FAquariaRoomClimate`: mean temperature, daily swing and warmest hour), the heat loss `HeatLossWPerK`, and the heaters (`FAquariaHeaterState`). A heater holds its model's power, dial and switching band, copied when it is installed (like filters, below), plus the player's setpoint and switch, its thermostat state (`bHeating`) and its energy meter. A heat loss of 0 holds the temperature fixed: tanks built without a size, which most tests use, and version 7 saves until their tank sets it.
- **`FAquariaWaterState`:**
  - Volume, temperature, and the masses of ammonia, nitrite, nitrate and dissolved oxygen.
  - Alkalinity and dissolved inorganic carbon (M10). The pH is derived from them, with the temperature, at the end of every step and after every player action that changes them. It is stored, and saved, so readers need no solver, but it is never set on its own.
  - Suspended degradable and inert particulates, and suspended organic N.
  - Floating algae (M8): their dry mass and the nitrogen they hold. They are kept apart from the particulates because filter sponges cannot catch them.
  - Dissolved organics (M11), in mg: the yellow-brown compounds, tannins from driftwood and the dissolved share of decomposed waste. They tint the water and dim the light. They hold no nitrogen in the model.
  - **Clarity (particulates, floating algae and the organics' tint) is tracked separately from dissolved chemistry.**
- **`FAquariaFishState`:**
  - Stable `FishId`, species id, body mass and hunger (0 full .. 1 hungry).
  - Pending excretion: nitrogen from meals not yet released.
  - Stress (0 calm .. 1), health (1 full .. 0 dead) and what is harming it (M9).
- **`FAquariaTankSpecies`** (M9), the tank's species table, one entry per species: its tolerated temperature and pH ranges, adult body mass and length, the group size it needs (`SocialGroupMinimum`) and its aggression (0 peaceful, 0.5 semi-aggressive, 1 aggressive). Copied from the species' content when the tank starts or loads (`FAquariaSimulation::SetSpecies`), so `Step()` needs no content lookups; unlike filters, the table follows content changes. A fish whose species has no entry is judged on the water's chemistry and its hunger only.
- **`FAquariaDeadFish`** (M9), one per fish that died and is still in the tank: its `FishId` and species, its body mass, the dry mass still to rot and the nitrogen still in it, when it died and what stressed it most (the cause of death).
- **`FAquariaFilterState`:**
  - Stable `FilterId` and `TankId`, plus model values copied at installation.
  - Power, the pump's life and condition (0..1, M16), current flow and energy used.
  - How much its return stirs the surface (`SurfaceAgitation`, M14: 1 for a canister's nozzle) and, for an air-driven filter, the water it lifts per litre of air (`AirLiftWaterPerAir`, 0 for a filter with its own pump) and the air it gets now (`DrivingAirLph`).
  - Media slots.
- **`FAquariaMediaSlotState`:**
  - Stable `SlotId` and the process (mechanical, biological or chemical).
  - Debris capacity, bio capacity, and trapped debris (degradable, inert, organic N).
  - Ammonia-oxidizing (AOB) and nitrite-oxidizing (NOB) bacteria maturity, each 0..1.
  - The medium (M11): its `MediaId` and capture efficiency (mechanical). For chemical media: the target (dissolved organics or ammonia), efficiency, capacity and load. These are copied from the medium's content when it goes in. A slot keeps its id when its medium is swapped.
- **Tannins** (M11), on each aquascape item (`FAquariaScapeItemState`): the tannins it can still release (mg) and the share of what is left that it releases per day. Driftwood has them; rocks and plants have none. Resizing an item scales what it has left with the square of its scale.
- **`FAquariaPlantState`** (M7), one per planted aquascape item, keyed by the item's id:
  - The plant's spec (`FAquariaPlantSpec`: full-grown dry mass at scale 1, growth rate, light half-saturation, nitrogen fraction, temperature range), copied from the item's content.
  - Its full-grown dry mass at its item's scale (spec × scale²), its current dry mass and the nitrogen it holds, and when it was planted.
  - Kept apart from the item's placement (`FAquariaScapeItemState`): growth never moves or resizes what construction placed.
- **Plant litter** (M7), on the tank: the dry mass and organic nitrogen of shed leaves and dead algae film rotting on the substrate.
- **Algae film** (M8), on the tank: the dry mass and nitrogen of the algae growing on the glass and decor. Coverage = film ÷ (`AlgaeFilmCapacityMgPerL` × volume), from 0 to 1.
- **`FAquariaNitrogenLedger`:**
  - Sources: food, basal excretion, source water, nitrogen in plants added (planting, or a plant item made larger), the tissue of fish that die (M9: living tissue is outside the system, a body is inside it).
  - Sinks: retained by fish, water changes, discarded debris, nitrogen in plants removed (a plant item removed or made smaller), trimmings, dead fish taken out (M9).
  - Diagnostics: the sanitize correction.
  - Invariant: *Δ system N = Δ (sources − sinks)*, where system N = water (including floating algae) + trapped debris + fish pending excretion + plants + plant litter + algae film + dead fish + the ammonia held by zeolite (M11). Algae add no ledger entries: they only move nitrogen between pools inside the tank.

Filter model values are copied into the filter state at installation, which keeps `Step()` free of content lookups. They are saved with the filter and not refreshed from the data assets on load (M4): a saved filter keeps the values it was installed with, so tuning a model's data never changes an aquarium in progress. Since M14 the player can swap a filter for another model (§6, ReplaceFilter), which copies that model's values.

## 4. Time
`FAquariaSimClock` (defaults are placeholders):
- `StepSeconds` = 60 game seconds per step.
- `TimeScale` = 60 game seconds per real second.
- A real frame delta is clamped to `MaxRealDeltaSeconds` (0.25 s).
- At most `MaxStepsPerAdvance` (240) steps run per frame. Game time over that cap is dropped and counted in `DroppedSeconds`, so a pause or hitch never triggers a huge catch-up.
- Pause stops accumulation.

**Time of day** (M7): a game starts on day 1 at 09:00 (`AquariaUnits::StartHourOfDay`), and `AquariaUnits::HourOfDay` gives the hour at any game time. Since M13 the tank's light comes from its lights (`FAquariaLightState`), each on its own daily timer: lit from `OnHour` until `OffHour`, over midnight when `OffHour` is earlier, never when they are equal, and all day for 0 to 24. A switched-off light stays dark whatever its timer says. The tank's light level is the sum of its lit lights' intensities, clamped to 0..3 (`GetLightLevelAt`); a tank without lights is dark, so its plants and algae do not grow. The slice's light is on 10:00–20:00 at intensity 1, as the M7 placeholder schedule was.

**Game days** (M17): days turn at midnight. `AquariaUnits::DayNumber` gives the day at any game time (1 on the first) and `DayEndSeconds` the game time its midnight falls at. The first day is 15 h long (09:00 to midnight); every later one is 24 h. Each tank's day is tallied on its own clock (§7.10).

## 5. Step order (one fixed step of Δt)
The order follows Technical Architecture §5 and avoids double counting.

0. **Equipment** (M13). The light level is read at the hour the step starts. Each lit light uses its power for the step, and each air pump runs (`bRunning`) if its mode says so at that light level (`LightsOff`: while the level is 0) and uses its power while it does. The step report adds the energy (`LightEnergyWh`, `AirPumpEnergyWh`). The same light level drives plants and algae (step 3), and the running airflow drives gas exchange (steps 5 and 6). Then the running airflow is shared equally among the tank's air-driven filters (M14, `UpdateAirDrivenFilters`): each gets `DrivingAirLph`, and its flow follows at once (step 4's formula).

   **Automatic feeders** (M15, `FeedFromFeeders`). Each switched-on feeder gives every feeding whose hour falls in the step's span of the clock, [start, end): the step from 10:59 to 11:00 does not feed at 11:00, the next one does. The end of one step is the start of the next, computed the same way, so a feeding is never given twice or missed between steps, whatever the step's length; a step longer than a day gives a feeding once per day it covers. A step's feedings are given in time order (feeders in their order at the same moment), so in a long step the hopper runs out on the latest. A feeding drops the portion, or what is left in the hopper if that is less, through `Feed()`, as the player's Feed does (§6): the fish eat at the start of the step, and the ledger counts it as food. With the hopper empty, the feeding is missed: nothing falls in, and the feeder counts it. The step report lists each feeding (`FeederFeedings`: the feeder, when it was due, its hour, whether it was missed and what the fish ate), which the game shows as pellets under the feeder's drum and in the HUD's feedback. Each feeding given wears the feeder's drum (M16, §7.9). A jammed drum (condition 0) turns no food out, however full the hopper: the feeding is missed and marked `bJammed`.
1. **Fish.**
   - **Stress and health** (M9), judged on the water at the start of the step. Each stressor is 0..1:
     - ammonia: total ammonia as NH3 × the toxicity factor, ramping from `FishAmmoniaStressStartMgPerL` (0.25) to full at `FishAmmoniaStressFullMgPerL` (2.0). Only free ammonia (NH3) is toxic, and its share of total ammonia rises steeply with pH and temperature: the factor is that share ÷ its share at pH 7.5 and 25 °C (Emerson et al.: pKa = 0.09018 + 2729.92/T in kelvin). It is 0.32 at pH 7, 0.20 at pH 6.8 and about 3.0 at pH 8. The reference was pH 7 until M10, when the pH started to follow the water: a well-aerated soft-water tank settles near pH 7.2–7.5, where the old reference made every slice reading about three times as harmful as the thresholds intend (a balancing choice, `FAquariaFishHealth::ReferencePh`);
     - nitrite (as NO2): 0.25 to 2.0 mg/L; nitrate (as NO3): 40 to 200 mg/L, a slow chronic stress;
     - oxygen: from below 5 mg/L to full at 2 mg/L;
     - temperature and pH: 0 inside the species' tolerated range, full 4 °C or 1 pH unit outside it;
     - hunger: from hunger 0.8, rising to `FishHungerStressMax` (0.6) at hunger 1, so starvation alone slowly harms;
     - group: a group-living fish (`SocialGroupMinimum` > 1) is stressed by `FishGroupStressMax` (0.4) × the share of its minimum group that is missing, counting itself: a lone fish of a species that needs 6 gets 0.33, one that needs 2 gets 0.2, and a complete group none;
     - tankmates: the worst harassment by another living species, its aggression × a size factor (in full from a tankmate the fish's length or longer, to nothing from one half its length or shorter), × `FishTankmateStressMax` (0.6).
   - The fish's stress moves toward 1 − Π(1 − stressor): up with a time constant of 2 hours, down with 12 hours (fish calm down slowly).
   - Above `FishStressHarmThreshold` (0.5) a fish loses health: up to `FishHealthLossPerDay` (1.0) a day at full stress, falling linearly to 0 at the threshold, divided by the fish's resilience. Below `FishStressRecoveryThreshold` (0.25) it recovers up to 0.2 a day at no stress. Between the two its health holds. Resilience is 1 ± `FishResilienceSpread` (0.2), derived from the fish's id, so individuals differ but never change.
   - **What harms it** (`HarmCause`): the main stressor whenever the stressors alone add up to harmful stress (0.5 or more), kept while its stress eases from there and still harms, cleared once its stress is below 0.5. Stress lags the water, so a fish can still die in the hours after its water is fixed; it is then blamed on what harmed it, not on the stressors of that moment.
   - **A fish whose health reaches 0 dies.** Its body stays in the tank as an `FAquariaDeadFish`: dry mass = body mass × `FishBodyDryMassFraction` (25%), nitrogen = body mass × `FishBodyNitrogenFraction` (3%), which the ledger records as added by dead fish, plus the meal nitrogen it had not yet excreted. Its cause is what harmed it (its largest stressor if nothing had). The step report lists each death.
   - Hunger += `HungerRisePerDay`·Δt.
   - Pending excretion is released as ammonia with time constant τ (`ExcretionTimeConstantHours`): released = pending·(1 − e^(−Δt/τ)).
   - Basal excretion: `BasalExcretionMgNPerGramPerDay` × body mass × Δt. This is a ledger source.
   - Excreted ammonia becomes ammonium, taking up a proton: alkalinity rises by 3.573 mg CaCO3 per mg N (M10).
   - Respiration oxygen demand: `FishOxygenUseMgPerGramPerHour` × mass × Δt.
2. **Decomposition.**
   - Degradable particulates decay in the water *and in filter media*: fraction 1 − e^(−k·Δt), with k = `OrganicDecayPerDay`.
   - The organic N they hold becomes ammonia, raising the alkalinity by 3.573 mg CaCO3 per mg N, as excretion does (also for litter and dead fish below).
   - Plant litter rots at its own rate, `PlantLitterDecayPerDay` (0.1), all of it (no inert share); its nitrogen becomes ammonia.
   - Dead fish (M9) rot at `DeadFishDecayPerDay` (0.5): that share of each body's remaining mass and nitrogen per day, the nitrogen as ammonia. A body rotted down to `DeadFishGoneFraction` (5%) of its dry mass is gone, the rest rotting at once (the report lists it as rotted away). A 2 g fish left in the tank releases its 60 mg N within about 6 days.
   - Oxygen demand: `DecayOxygenUseMgPerMg` × mass decomposed.
   - *Trapped waste keeps releasing ammonia until the media are cleaned.*
   - A share of all decomposed mass stays in the water as dissolved organics (M11): `DecayDissolvedOrganicsFraction` (5%). This covers particulates in the water and in media, litter and dead fish.
   - **Dissolved organics** (M11):
     - Each aquascape item releases 1 − e^(−rate·Δt) of the tannins it has left. New driftwood's rate is 0.03 a day, about 3% a day.
     - Bacteria break down the organics in the water at `DissolvedOrganicsBreakdownPerDay` (a rate constant of 0.02 a day, about 2% a day). This applies to the amount after this step's decay and before the tannin release.
3. **Plants** (M7) **and algae** (M8). Plants, per plant, with M its dry mass and F its full-grown dry mass:
   - **Growth** (dry mg) = `MaxGrowthPerDay` × light × temperature × nitrogen × CO2 × room × M × Δt, where each factor runs from 0 (stops growth) to 1:
     - light = L/(L + `LightHalfSaturation`) while the light is on, 0 while it is off. L is the light reaching the plants: the light's level × the tint's transmission (M11);
     - temperature = 1 within the plant's range, falling linearly to 0 over `PlantTemperatureFalloffC` (5 °C) outside it;
     - nitrogen = N/(N + `PlantNitrogenHalfSaturationMgNPerL`), with N = ammonia + nitrate in mg N/L (0.2 mg N/L gives half speed);
     - CO2 (M10) = C/(C + `PlantCarbonDioxideHalfSaturationMgPerL`), with C the free CO2 in mg/L and a half-saturation of 2 mg/L, the low end of published values for submerged plants (2–9 mg/L). In the slice tank (2–4 mg/L of CO2 from the fishes' breathing) plants grow at roughly half to two-thirds of their best rate, as in a tank without added CO2, and cannot strip the water of CO2 fast enough to push the light hours' pH far up;
     - room = 1 − M/(`PlantMaxFullness` × F), with `PlantMaxFullness` 2.0, so growth slows as a plant fills in and stops at twice full size.
   - **Uptake** = growth × the plant's `NitrogenFraction`, taken from ammonia first and then nitrate. When the water holds less than all the plants need, every plant's growth is scaled down by the same share, so no pool goes negative. Taking up ammonium releases a proton and taking up nitrate takes one up: the alkalinity changes by 3.573 mg CaCO3 per mg N, down for ammonium and up for nitrate (algae alike).
   - **Oxygen:** growth releases `PlantOxygenPerDryMassMg` (1.2) mg O2 per mg grown, added to the water; respiration uses `PlantRespirationMgO2PerGramPerHour` (0.3) mg O2 per g of plant per hour, day and night, and joins the oxygen demand of step 5.
   - **CO2** (M10): photosynthesis (plants and algae) takes one CO2 per O2 it releases, 44.009/31.998 mg CO2 per mg O2 × `RespiratoryQuotient` (1.0), from the water's inorganic carbon and never more than it holds.
   - **Shedding** = (`PlantLeafTurnoverPerDay` (0.01) × M + `PlantOvergrowthSheddingPerDay` (0.05) × max(M − F, 0)) × Δt, from the mass before this step's growth. Shed leaves take their share of the plant's nitrogen and settle on the substrate as litter (step 2). They do not cloud the water or reach the filter.
   - An untrimmed plant in good conditions (plenty of nitrogen and CO2) overgrows until growth meets shedding: about 1.44 × full size for a fast plant (`MaxGrowthPerDay` 0.3), whose growth from half to full size takes about 15 days. Short of CO2 it grows and overgrows less.

   Algae (M8) come in two pools: a **film** on the glass and decor (`AlgaeFilmMg`) and **floating algae** in the water (`SuspendedAlgaeMg`, "green water"). Each grows logistically, with A its mass and C its capacity:
   - **Growth** (dry mg) = max rate × light × nitrogen × plants × (A + seed × C) × (1 − A/C) × Δt, never past C. The seed term stands for spores that are always present, so a clean tank still grows algae.
     - light = L/(L + `AlgaeLightHalfSaturation` (0.3)) while the light is on, 0 while it is off. L is the light in the water, as for plants;
     - nitrogen = N/(N + K), with N = ammonia + nitrate in mg N/L and K = 3 mg N/L for the film and 5 for floating algae. Algae need far richer water than plants (K = 0.2) to grow fast, so plants win at low nitrate;
     - plants = 1/(1 + plant dry mass per litre ÷ `AlgaePlantHalfSuppressionMgPerL` (140)): plants compete for light and nitrogen, and 140 mg of plants per litre halves the algae's pace;
     - film: max rate `AlgaeFilmMaxGrowthPerDay` 1.6, capacity `AlgaeFilmCapacityMgPerL` 3 mg/L (full coverage), seed 1%;
     - floating algae: max rate `AlgaeGreenMaxGrowthPerDay` 1.5, capacity `AlgaeGreenCapacityMgPerL` 20 mg/L, seed 0.1%.
   - **Nitrogen:** growth takes `AlgaeNitrogenFraction` (7%) of its mass in nitrogen, from the same pools as plants (ammonia first, then nitrate). When the water holds less than plants and algae need together, all of them grow less by the same share.
   - **Oxygen:** growth releases `AlgaeOxygenPerDryMassMg` (1.2) mg O2 per mg; respiration uses `AlgaeRespirationMgO2PerGramPerHour` (0.3) per g per hour, day and night.
   - **Die-off**, from the step's starting mass: fraction 1 − e^(−loss·Δt), with loss `AlgaeFilmLossPerDay` 0.05 for the film and `AlgaeGreenLossPerDay` 0.2 for floating algae. Dead film settles as litter (step 2); dead floating algae become degradable particulates, which the sponge can catch. Each takes its share of the pool's nitrogen.
   - The panel's growth rate is the net rate for a thin film: max rate × (light hours ÷ 24) × the factors − loss (`GetAlgaeFilmNetGrowthPerDay`). Positive, a thin film doubles in ln 2 ÷ rate days.
4. **Filtration**, per filter:
   - **Flow** = nominal × worn pump factor × (1 − `MaxCloggingFlowLoss`·load^`CloggingFlowExponent`) × media resistance.
     - The worn pump factor (M16, `AquariaWear::GetWornPumpFactor`) is 1 − `WornFlowLoss` (0.4) × (1 − condition)², and 0 once the pump has failed (§7.9).
     - Load is the mechanical debris ÷ capacity, from 0 to 1.
     - Flow is 0 when unpowered and is never negative.
     - An air-driven filter (a sponge filter, M14) has no pump of its own: its nominal is min(nominal, `AirLiftWaterPerAir` × the air it gets), so it stands still while no air pump runs. The catalog's sponge filter lifts 1.5 L of water per litre of air, up to 300 L/h: the slice's 150 L/h air pump moves 225 L/h through it.
   - **Pass fraction** (well-mixed tank): p = 1 − e^(−flow·Δt/V). This is the share of tank water that passes through the filter during the step.
   - **Mechanical** media work in series:
     - A medium captures p_remaining × its capture efficiency × (1 − `CloggedCaptureEfficiencyLoss`·load) of each particulate pool. The capture efficiency is the medium's own (M11): coarse sponge 0.6, fine floss 0.9. Until M11 it was one tuning value, 0.6.
     - Capture is limited by the medium's remaining capacity.
     - It moves solids from water to media and removes no dissolved compounds.
     - Floating algae pass through (M8): they are too fine for sponges.
   - **Biological** (Monod kinetics):
     - The rate of ammonia → nitrite is Σ(capacity·AOB maturity) × T-factor × pH-factor × O2/(O2+K_O2) × NH4/(NH4+K_NH4).
     - That rate is limited by the ammonia passing through (ammonia·p) and by available oxygen.
     - Nitrite → nitrate works the same way with NOB maturity.
     - Oxygen use is 3.43 mg O2 per mg N for ammonia and 1.14 for nitrite (standard stoichiometry).
     - Ammonium → nitrite releases two protons per nitrogen: alkalinity falls by 7.146 mg CaCO3 per mg N oxidized (M10). Nitrite → nitrate changes no charge. Net of the ammonium the fish made (+3.573), every mg N that ends as nitrate costs the water 3.573 mg CaCO3 of KH: this is what runs a tank's KH down between water changes.
     - **Nitrate is never removed by nitrification.**
   - **Bacterial growth**, per medium:
     - dM/dt = growth × T·pH × substrate availability × (M + `MaturitySeed`) × (1 − M) − `StarvationDecayPerDay` × M × (1 − availability).
     - Availability is substrate/(substrate + K), or 0 when there is no flow.
     - AOB grows faster than NOB (`AobGrowthPerDay` 0.25 vs `NobGrowthPerDay` 0.18). That's why nitrite peaks after ammonia.
   - **Chemical media** (M11) act after the bacteria, in series, each on its one target. Activated carbon takes dissolved organics; zeolite takes ammonia.
     - Each takes p_remaining × its efficiency × (1 − saturation) of its target, where saturation = load ÷ capacity. It never takes more than its remaining capacity. What it takes becomes its load.
     - A full medium does nothing until it is replaced.
     - Zeolite's load is nitrogen still in the system. Replacing the zeolite records it as removed by maintenance.
     - Zeolite exchanges ammonium for sodium or calcium, so it leaves the alkalinity unchanged. The ammonia it holds is never nitrified, so it uses up no KH.
     - Zeolite takes ammonia the bacteria would have fed on, so a new filter's bacteria grow more slowly while it is in.
5. **Oxygen.**
   - Respiration (fish and plants) and decomposition consume oxygen, never more than is present. Decomposition continues without oxygen (anaerobic, simplified).
   - Then surface gas exchange relaxes oxygen toward saturation: O2 → Sat − (Sat − O2)·e^(−K·Δt).
     - K = `BaseReaerationPerHour` (0.05) + `FlowReaerationPerTurnover` (0.1) × the filters' agitating turnovers per hour + `AirReaerationPerAirTurnover` (0.5) × air turnovers per hour (M13: the running air pumps' airflow ÷ the volume). Bubbles stir the surface; the air they carry is not itself counted as dissolving.
     - Agitating turnovers (M14) are Σ(flow × the filter's `SurfaceAgitation`) ÷ the volume: a canister's nozzle counts its flow once (1), a hang-on-back's waterfall twice (2), an internal filter's outlet 1.2 times and a sponge filter's gentle return half (0.5). A sponge filter's air is the air pump's, already counted in the air term.
     - Saturation is a standard cubic fit, about 8.2 mg/L at 25 °C.
6. **CO2** (M10).
   - Respiration and decomposition release CO2 with their oxygen demand: 44.009/31.998 mg CO2 per mg O2 × `RespiratoryQuotient` (1.0). Decomposition without oxygen still releases it.
   - Then free CO2 moves toward equilibrium with the room's air: exchanged = (Ceq − C) × V × (1 − e^(−k·Δt)), with C the free CO2 in mg/L, Ceq = Henry's constant × `AirCarbonDioxidePpm` (800 ppm, an occupied room; about 1.2 mg/L at 25 °C), and k = `CarbonDioxideExchangeRatio` (0.9) × the oxygen exchange rate of step 5, filter flow and air included (CO2 diffuses a little slower than O2). Only the free CO2 counts toward the gap; bicarbonate is not a gas. The exchange is clamped so it never takes more carbon than the water holds.
7. **Heat** (M12). The water is one temperature (well mixed).
   - Each heater's thermostat decides at the start of the step. A switched-on heater heats below `SetpointC − band/2`, rests above `SetpointC + band/2`, and in between keeps doing what it did (the band is 0.5 °C for the slice's heaters). A heater uses its full power while it heats, and all of it warms the water.
   - The filter pumps add `PumpHeatToWaterFraction` (0.5, a *placeholder*) of their power while they run.
   - The heat in, H, is then constant through the step, so the water follows the exact solution T(Δt) = Teq + (T0 − Teq)·e^(−K·Δt/C) toward Teq = room + H/K, with the room's temperature at the middle of the step.
     - K, the heat loss in W/K, is (walls × `GlassHeatLossWPerM2K` 6) + (plan × (`SurfaceHeatLossWPerM2K` 8 + `FloorHeatLossWPerM2K` 2)), over the wetted walls and the floor plan. The walls count to the water level, substrate included (the wet substrate passes heat to the glass too). The tank actor sets K from the tank's size: 14.7 W/K for the slice (120 × 45 cm, the water level 47 cm above the floor).
     - C, the heat capacity, is the volume × `WaterHeatCapacityJPerLK` (4186, factual).
     - The time constant C/K is the time to close 63% of a gap: about 18 h for the slice's 227 L.
   - The room's temperature is a cosine around its mean: `DailySwingC` warmer at `WarmestHour` and as much colder twelve hours later. The slice's room is 21 ± 2 °C, warmest at 16:00.
   - The report records the heaters' energy, the pumps' heat, the heat lost to the room and the time the heaters heated. Heat in − heat lost = heat stored (C × ΔT), so heat balances like nitrogen.
   - The step runs last, so the step's chemistry and the fish use the temperature at its start.
   - The water is kept within 0–50 °C, the range a saved state may hold. Only content far from a real tank reaches either end: a room around freezing with no heater, or a room near 50 °C.
7b. **Wear** (M16, `AquariaEquipmentWear::ApplyWear`). Each filter running on its own pump, each heater switched on and each air pump that ran in step 0 loses Δt ÷ its life. A filter's pump wears faster while its mechanical media are clogged: × (1 + `CloggedExtraWear` (1) × load). A part already failed wears no further. The step used each part as it was at its start, so a pump's lower flow counts from the next step. A pump that fails shows it at once: its filter's flow, or the air-driven filters' share of the air, is set to 0 at the step's end, as a service restores it at once. A part whose condition falls below `ServiceSoonCondition` (0.25) or reaches 0 is listed in the report (`WearEvents`), which the HUD's feedback says. Feeders wear with their feedings (step 0).
8. **Validate.** Advance time, then clamp any negative or non-finite values (inorganic carbon included; alkalinity may be slightly negative, see §5.1). Each correction is logged and recorded. Then the pH is solved from the water's new alkalinity and carbon (§5.1).

Factors: T-factor = `NitrificationTemperatureCoefficient`^(T − 25 °C), clamped to 0.05..1.6. The pH factor is 1 at pH ≥ 7.0, falls linearly to 0.1 at pH 6.0 and on to 0 at `NitrificationStoppedPh` (5.0, M10): a tank whose KH has run out acidifies until its bacteria stall.

### 5.1 Carbonate chemistry (M10)
The pH follows from the charge balance of carbonate water:

alkalinity = C_T × (K1·H + 2·K1·K2) / (H² + K1·H + K1·K2) + Kw/H − H

with H = 10^(−pH), C_T the dissolved inorganic carbon (mol/L), alkalinity in eq/L, and K1, K2 (carbonic acid) and Henry's constant from Plummer and Busenberg (1982), Kw in the Harned and Owen form, all at the water's temperature (clamped to 0–40 °C). The right side rises with the pH, so `AquariaCarbonate::SolvePh` bisects it over pH 0–14 in 64 halvings. Free CO2 = C_T × H² / (H² + K1·H + K1·K2). At 25 °C, pK1 = 6.35: water of 1 dKH holding 2 mg/L of free CO2 is at pH 7.2.

- KH holds the pH up, CO2 pulls it down. Fish, bacteria and rotting waste breathe CO2 out day and night; plants and algae take it up while the light is on; the surface trades it with the air. So a stocked tank sits below the pH its KH would reach at air equilibrium, and a planted tank's pH dips at night and rises in the light (`Aquaria.Sim.Carbonate.DayNightSwing`).
- Nitrification uses up KH (§5 step 4). Water changes bring KH back (§6); buffer raises it at once. Without either, a soft-water tank's KH runs out within weeks and its pH falls ("old tank syndrome"), stalling its bacteria (§7.3).
- Alkalinity can go slightly negative in acid water (more strong acid than buffer, below about pH 4.5–5): the charge balance handles it, the panel shows 0 dKH, and saved states may hold −100 to 1000 mg/L.
- `InorganicCarbonForPh` gives the carbon that holds a pH at an alkalinity, or 0 when even no carbon cannot (water too soft for that pH): tank setups (`AquariaCarbonate::SetKhAndPh`) and the version 5 → 6 save migration use it.

## 6. Player actions (applied immediately)
- **Feed(food mg).** Hungry fish eat in proportion to appetite (hunger × `DailyRationFractionOfBodyMass` × body mass). Of the eaten nitrogen:
  - 30% is retained in fish tissue (a ledger sink);
  - 15% leaves in feces, which become particulates;
  - 55% becomes pending ammonia excretion.

  Uneaten food becomes particulates.

  `Feed()` returns the food eaten (mg) and, through an optional out-parameter, reports an `FAquariaFeedResult`: what each fish ate and what was left over. Presentation shows this outcome in whole pellets (M2; see §6.1).
  The game's Feed command adds one portion: `FeedPortionFractionOfDailyRation` (25%) of the fish's daily ration, at least `MinFeedPortionMg` (10 mg). Both are set on the tank actor.
- **ApplyWaterChange(fraction).**
  - Dilutes every dissolved and suspended pool by the fraction, floating algae included (M8).
  - Replacement water is at tank temperature, oxygen-saturated, and carries `SourceWaterNitrateMgNPerL` of nitrate.
  - It also has the source water's KH and pH, `SourceWaterKhDkh` (2.0) and `SourceWaterPh` (7.0): soft tap water holding some CO2 (M10, *placeholders*). Its alkalinity and carbon mix in by the fraction, and the pH is solved again at once. Tuning validation refuses a source water whose KH and pH together would need more free CO2 than real water holds (`AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL`, 100 mg/L); a tank setup that would gets a warning, since its extra CO2 simply escapes.
- **AddBuffer** (M10) doses sodium bicarbonate: alkalinity rises by `BufferDoseDkh` (0.5 dKH) and the inorganic carbon by one CO2 per equivalent, up to `AquariaCarbonate::MaxBufferedKhDkh` (20 dKH; a smaller dose fills it, and at the limit nothing is added). The pH steadies and rises a little. It removes no nitrogen. The water panel's "Add buffer" button reaches it through `FAquariaSimulation::AddTankBuffer(TankId)`, which refuses an unknown tank with a warning.
- **CleanMedia(method):**

| Method | Debris removed | Bacteria lost |
|---|---|---|
| Gentle rinse in tank water | 80% | 10% |
| Rinse under tap water | 95% | 60% |
| Replace | 100% | 100% |

Discarded debris nitrogen is recorded as removed. Cleaning a sponge harms only the bacteria living on that sponge. Rinsing does not restore chemical media. Replace empties them, and the ammonia zeolite held is recorded as removed (M11). The filtration panel offers chemical media only Replace.

In the game, Replace puts in fresh media with the tank catalog's current values when the catalog has that medium, as a swap does. Otherwise it keeps the slot's saved values. So content changes reach replaced media.

- **ReplaceMedia(slot, medium)** (M11) swaps a slot's medium for another of the same process.
  - The slot keeps its id and takes the new medium's values, starting empty: no debris, no bacteria, no load. What the old medium held leaves the tank, recorded as removed by maintenance.
  - A medium of another process, or an unusable medium, is refused with a warning and changes nothing.
  - The HUD swaps only to the media the panel offers (`AquariaFilterView::GetSwaps`). It never offers the same medium again while it works, because that would throw its bacteria away without the panel's confirmation.
  - In the game, the filtration panel offers the tank's media catalog (`UAquariaFilterMediaCatalog`): fine floss for the sponge, zeolite for the carbon, and fresh carbon for an inert chemical slot. A swap that throws bacteria away asks the player to confirm first.
  - It goes through `FAquariaSimulation::ReplaceTankMedia` and `UAquariaSimulationSubsystem::ReplaceFilterMedia`.

- **Heater actions** (M12). The equipment panel reaches them through `FAquariaSimulation` (`SetTankHeaterSetpoint`, `SetTankHeaterPowered`, `ReplaceTankHeater`). They refuse an unknown tank with a warning; an unknown heater or an unusable model returns false. Either way nothing changes.
  - **SetHeaterSetpoint** turns the thermostat, kept on the heater's dial (18–32 °C). The panel turns it 0.5 °C a click; the HUD refuses a setting off the dial rather than clamping it, and says which fish a setting does not suit.
  - **SetHeaterPowered** switches the heater on or off. Off, it never heats and the water drifts toward the room. The panel asks the player to confirm switching it off.
  - **ReplaceHeater** puts a heater of another model in one's place. It keeps the heater's id, switch and setpoint (kept on the new dial) and starts a new energy meter. In the game, the tank swaps only to the catalog's heaters that fit (`AAquariaTankActor::CanFitHeater`: enough water above the substrate, clear of the filter's pipes and of the aquascape).
  - A tank's setup installs its starting heater; a version 7 save takes the setup's heater on load. Since M22 a tank without a heater can have one installed, and its heater can be taken out (§7.15).
- **Light actions** (M13). The equipment panel reaches them through `FAquariaSimulation` (`SetTankLightSchedule`, `SetTankLightPowered`, `ReplaceTankLight`). They refuse an unknown tank with a warning; an unknown light, hours off the clock or an unusable model return false. Either way nothing changes.
  - **SetLightSchedule** sets the timer's hours (each 0..24). The panel moves either end an hour a click (`TimerStepHours`), offering a step only if it gives the longer or shorter day its button promises and leaves the light on some hours (24:00 and 00:00 are the same hour). The HUD refuses hours off the clock and a timer that never lights the tank ("to darken it, switch it off"); setup validation warns about one. Its feedback gives the new day's length and, past 10 hours, says that a long day feeds algae.
  - **SetLightPowered** switches a light on or off. The panel asks the player to confirm switching it off: plants stop growing while the tank is dark.
  - **ReplaceLight** puts a light of another model in one's place, keeping its id, timer and switch, with a new energy meter. In the game, the tank swaps only to the catalog's lights no longer than the tank is wide (`AquariaLightLayout::CheckFits`); a light meant for other tank volumes is offered with a note.
- **Air pump actions** (M13), through `SetTankAirPumpMode` and `ReplaceTankAirPump`, which refuse as the light actions do.
  - **SetAirPumpMode** chooses Off, Always or At night (while the lights are off). An invalid mode is refused (an installed pump with an invalid mode is set to Off). The panel highlights the mode in use and does not offer it again.
  - **ReplaceAirPump** puts another model in one's place, keeping its id and mode, with a new energy meter. In the game, the tank swaps only to air pumps whose stone fits inside the glass, 1 cm from the filter's pipes, the heater and the aquascape, with the pump's body 1 cm from the canister on the shelf (`AquariaAirPumpLayout`); a refusal names the cause.
  - A tank's setup installs its starting light and air pump; a version 8 save takes the setup's on load. Since M22 a tank without one can have one installed, and either can be taken out (§7.15).
- **ReplaceFilter** (M14) puts a filter of another model in one's place, through `FAquariaSimulation::ReplaceTankFilter`, which refuses an unknown tank with a warning; an unknown filter or an unusable model returns false, changing nothing.
  - It keeps the filter's id, tank and switch. The pump is new (condition 1) with a new energy meter, and the media are the model's, new.
  - What the old media held (debris, a chemical medium's load) leaves the tank, recorded as removed by maintenance.
  - **The bacteria move with the biological media.** Each group's population (capacity × maturity, summed over the old media) is spread evenly over the new media that host bacteria, up to full maturity; what does not fit is lost (`PreviewFilterSwap`). A smaller filter is mature at once; a larger one starts part mature (60 mg N a day of bacteria in media for 135 start 44% mature). This is how aquarists keep a tank cycled through a filter change: they move the old filter's media or let the new one run beside it.
  - An air-driven filter takes its share of the running air at once (`UpdateAirDrivenFilters`, with the host's tuning), so the panels show its flow. The light and air pump actions do the same: the tank's own actions know only the default tuning's clogging terms, so the host's actions (`FAquariaSimulation`) redo the air-driven flow with the host's tuning, as the next step will.
  - In the game, the filtration panel offers the equipment catalog's other filters on the tank's first filter, each with what it would do here (flow or air drive, the bacteria that move over, the tank volume it suits) or why it does not fit (greyed out). A swap asks the player to confirm: every medium goes. The tank swaps only to the catalog's filters that fit (`AAquariaTankActor::CanFitFilter`): deep enough water, room across and front to back, clear of the heater, the air pump's stone and airline, and the aquascape, whose refusal names the item and where it stands.
- **Feeder actions** (M15), through `FAquariaSimulation` (`SetTankFeederSchedule`, `SetTankFeederPortion`, `SetTankFeederPowered`, `RefillTankFeeder`, `ReplaceTankFeeder`). They refuse an unknown tank with a warning; an unknown feeder, a schedule that is not usable, a portion off the model's range or an unusable model return false. Either way nothing changes.
  - **SetFeederSchedule** sets the feeding hours (sorted first). It refuses hours off the clock, two within an hour of each other (also around midnight) and more than the model gives a day. An empty schedule is allowed: the feeder then does not feed. A new schedule counts from the next step, as resetting a real feeder's clock does: moving a feeding already given today to a later hour gives it again today, and moving one not yet given to an hour already past skips it until tomorrow. The panel moves a time an hour a click, removes one, and adds one at the whole hour from 08:00 to 21:00 farthest from the others (`AquariaEquipmentView::FindFeedingToAdd`), offering only what keeps the schedule usable.
  - **SetFeederPortion** sets the food a feeding drops, within the model's range. The panel steps it by 50 mg, on whole steps.
  - **SetFeederPowered** switches it on or off. Off, it gives no feedings and counts none missed.
  - **RefillFeeder** fills the hopper and returns what it added. In the game the food it adds is paid for (§7.11, M18).
  - **ReplaceFeeder** puts a feeder of another model in one's place, keeping its id, switch, the feeding hours it can give (the first ones, if it gives fewer a day) and the portion (brought into its range), with its own hopper full and a new record. In the game, the tank swaps only to the catalog's feeders whose drum fits on the back rim and keeps 1 cm from the light bar, the filter, the heater's cable and the air pump's airline (`AquariaFeederLayout`); a refusal names the cause. Swaps of other equipment are refused if they would come within 1 cm of the feeder.
  - A tank's setup installs its starting feeder (the slice's is switched off, its hopper full); a version 10 save takes the setup's feeder on load. Since M22 a tank without one can have one installed, and its feeder can be taken out (§7.15).
- **ServiceEquipment** (M16) makes a worn or failed part as new (condition 1), through `FAquariaSimulation::ServiceTankEquipment`, which refuses an unknown tank with a warning; an unknown part, an air-driven filter (it has no pump: its air pump is serviced instead) and a light return false, changing nothing. A filter's flow and the air-driven filters' share of the air are worked out again at once. It touches nothing else: a filter keeps its media and bacteria, a heater its setting, a feeder its hopper and record. In the game, each card of a part that wears shows its condition, how long it has left at its present use and a service button ("Service pump", "Replace heater", "New diaphragm", "Clean drum"), offered below 99% (`AquariaWearView::AsNewCondition`); the HUD refuses a part that does not wear or is as new, and its feedback says what the service did. In the game a service is paid for at its model's service price (§7.11, M18). Swapping a part for another model (§6 above) also puts in a new one.
- **InstallTankHeater / InstallTankLight / InstallTankAirPump / InstallTankFeeder / RemoveTankEquipment** (M22) add and remove parts, through `FAquariaSimulation`.
- **BuyTank** (M23) registers a new aquarium's state and charges for it in one step, through `FAquariaSimulation::BuyTank`: the state must be valid and its id new, and the charge must name it; any refusal registers and charges nothing. `FAquariaTankSimulator::StartAt` first moves the new state to the room's game time (§7.16).
  - An install puts in a part of a model with the given id and settings: a heater's setpoint (kept on its dial), a light's timer, an air pump's mode, or a feeder's hours, portion (kept in its range) and switch, with its hopper full. Its energy meter and record start at zero.
  - It refuses, with a warning and changing nothing, an unknown tank, an invalid id, an id already used in the simulation, an unusable model (checked as a swap checks it, never clamped into use), and anything else the tank's validation refuses. The part is tried on a copy of the tank first.
  - The simulation does not limit how many of a kind a tank holds; the game installs one of a kind only into a tank that has none (§7.15).
  - The player's part replaces any the tank was still to take from its setup (an older save's, §6 above), so an install clears that kind's mark.
  - `RemoveTankEquipment(TankId, EquipmentId)` takes out a heater, light, air pump or feeder and says which kind it was. It refuses, with a warning, an unknown tank or part, and a filter: a filter is swapped, never removed (ReplaceFilter, above).
  - A removed feeder's hopper food goes with it. That food is outside the system's nitrogen until it is dropped, so removing it changes no balance.
  - Adding or removing a light or an air pump changes when the air pumps run and so the air-driven filters' flow, which is worked out again at once. With its only pump gone, a sponge filter stops; the panel warns of this before the removal.
- **RemoveDeadFish** (M9) takes every dead fish out of the tank. The nitrogen still in the bodies leaves the system (a ledger sink); the ammonia they already released stays in the water. The fish panel's "Remove dead fish" button and advice reach it through `FAquariaSimulation::RemoveDeadFish(TankId)`.
- **AddTankFish / RemoveTankFish** (M21) stock and rehome fish.
  - `FAquariaSimulation::AddTankFish(TankId, SpeciesId, Count)` adds Count fish of a species in the tank's species table and returns their ids. Each has a new id no other fish, tank or part uses, its species' adult body mass, full health, no stress and hunger 0.5.
  - It refuses, with a warning and adding none, an unknown tank or species, a count below 1, and more fish than the tank has room for. The room is `AquariaStocking::GetRoomForFish`: 64 fish at most (`AquariaFishLimits::MaxFishPerTank`), counting the dead until they are taken out.
  - `RemoveTankFish(TankId, FishId)` takes a living fish out for good. It refuses, with a warning, a fish below `FishRehomeMinHealth` (0.8; `AquariaStocking::CanRehome`): no one takes a sick fish, so a dying fish cannot be moved out to spare the day's care its death (§7.10). The ammonia it was about to excrete goes into the water at once, with the alkalinity excretion adds. The nitrogen it retained when it ate already left the books (Feed, above), so the system's nitrogen balances with no ledger entry.
  - The game reaches both through the simulation subsystem, which tells the tank's listeners (its fish school, the HUD). Purchases, with their price and refusals, are in §7.14.
- **SetSpecies** (M9) adds or replaces species table entries. The tank actor sends one entry per species it knows, from its content, when the tank starts and after every load: the stocked species, then its species catalog's (M21), so a fish bought of any offered species has values. `FAquariaSimulation::SetSpecies` refuses an invalid or repeated entry, changing nothing.
- **TrimPlant(item)** (M7) cuts a plant larger than `TrimTargetFullness` (0.8 of full-grown) back to it. The nitrogen in the cuttings leaves the tank (a ledger sink). `TrimAllPlants` does this for every plant. The plants panel offers Trim on plants more than 5% above the target and tells the player to trim overgrown plants (above 110%).
- **ScrubGlass** (M8) knocks `AlgaeScrubRemovedFraction` (90%) of the algae film loose into the water as degradable particulates, with its nitrogen. Nothing leaves the tank: the sponge catches the loose algae over the next hours (if it has room), or a water change takes them out, and what is left rots into ammonia. The algae panel offers it from 1% coverage and advises it from 25%; with the sponge half full or more, it advises rinsing the sponge first. `FAquariaSimulation::ScrubGlass(TankId)` refuses an unknown tank with a warning.
- **Planting** (M7). Placing a plant item in construction plants it at `NewPlantFullness` (0.5); a tank's setup plants its starting aquascape at its `InitialPlantFullness` (1.0 for the slice). Making an item larger or smaller keeps its fullness, so its mass and nitrogen change with scale²; removing it removes its plant. These go through `FAquariaSimulation::PutScapeItem`, `RemoveScapeItem` and `SetScape`, which keep plants and plant items in step, and the ledger records the nitrogen as added or removed with plants. When a tank starts or loads, `SyncPlants` plants any plant item without a plant (a version 2 save, for example), refreshes every plant's spec from the content, and removes the plant of an item whose content is no longer a plant; a plant whose content is missing keeps its saved spec. A refreshed spec keeps the plant's fullness, so content that changes a plant's full-grown mass rescales the saved plants on load, the ledger recording the nitrogen as added or removed with plants. Unlike filters (§3), plants follow content changes: a species' traits are content, not a purchase.

In the game (M3), the water panel's water-change buttons and the filtration panel's media buttons reach these through `FAquariaSimulation::ChangeTankWater(TankId, fraction)` and `CleanTankMedia(TankId, FilterId, SlotId, method)`. Both refuse an unknown tank, filter or slot, and a fraction outside (0, 1], with a warning, and change nothing. Rinsing under tap water and replacing media ask the player to confirm first.

### 6.1 How a feeding is shown (presentation only, M2)
`Feed()` decides everything when it runs. The visible food only shows that result and never changes the simulation. The code is `UAquariaFishSchoolComponent::MakeFeedingPellets` and `FAquariaFishSchoolSim::DropFeeding`.
- **Pellet count:** `ceil(food mg / 5 mg)`, at least 1 and at most 120. Above 120, each pellet stands for more food.
- **Meal and waste pellets:**
  - The eaten share of the pellets is rounded to whole pellets, with the rounding carried from one feeding to the next: what was eaten so far minus the meal pellets shown, always within half a pellet. So over many feedings the meal pellets shown follow the food eaten, and fish that eat a little at every feeding are still seen eating every few feedings (rounded afresh each time, 16.67 eaten pellets would show as 17 every time, and a third of a pellet never). A feeding in which no fish ate (no finite meal of more than 0 mg) shows no meal pellets and leaves the carry as it was, whatever eaten amount it reports.
  - These meal pellets are split between the fish in proportion to what each ate in the simulation. Each fish first gets its whole share. A share less than 1e-9 below a whole number counts as that number: meals in whole proportions, computed in floating point, can give a share an ulp short of it.
  - The pellets left over go one each to the fish with the largest rounding remainder plus **rounding credit**.
    - A fish's credit is everything it is still owed: its shares so far minus the pellets it was shown. It is carried from one feeding to the next and never clamped, so nothing owed is dropped.
    - So fish with equal meals take turns at the odd pellet. In the slice, the 12 neons are each owed half a pellet per feeding, and each gets one every other feeding.
    - In M2 every fish is equally hungry, so the meal proportions are fixed (to the last bit or so: the species' hungers drift apart by about 1e-16, which the 1e-9 tolerance absorbs). For the slice's stocking, each fish is then shown its share of the meal pellets to within 4/3 of a pellet, the worst case an exhaustive search found (`Aquaria.Fish.School.PelletRoundingTakesTurns` replays it), and to within half a pellet when all 60 pellets of every slice feeding are eaten (other fixed sizes eaten in full reach up to 1.25 pellets; 59 pellets reach 0.99 and 50 reach 0.75). That holds while a feeding shows at most 115 meal pellets; the slice's portion is 60 (300 mg at 5 mg a pellet). A portion of more than 575 mg (a portion fraction above about 0.479 for the slice) or smaller pellets can show more: a 576 mg portion eaten in full shows 116 meal pellets, and with the eaten count's carry about 570 mg eaten can. Such feedings can reach 1.4 pellets with 116 meal pellets and 1.5 with 119 or 120, the pellet cap. The same test measures about 1.2 pellets for 4 fish with changing meals (1.15 over 200 feedings) and 1.009 over 3,218 random feedings.
    - Against the food a fish actually ate, the eaten count's rounding adds at most half a pellet times the fish's share of the meals: at most 4/3 + 1/8 of a pellet for a gourami, whose share is the largest (a quarter), for feedings of at most 115 meal pellets. `Aquaria.Fish.School.SliceFeedingsThroughTheSimulation` feeds the slice through the simulation itself and shows it as the school does. On its feedings, found by a search during review, a gourami ended 1.5 pellets from its share before the tolerance existed (shown without the eaten count's carry, as the school showed feedings then; with the carry it would have been 1.25); now the worst is 1.0, and 1.033 against the food eaten.
    - No fixed bound holds once meals change between feedings (M3, when each fish eats by its own hunger). A fish gets at most one leftover pellet per feeding, so meal sequences chosen to be as bad as possible can push one fish's running error to nearly (n - 1) / 2 pellets for n fish that eat: 1.5 for 4, 2.5 for 6, 9.5 for 20. The worst case grows linearly with the number of fish that eat; a rule that can give a fish owed more than a pellet more than one leftover would bound it. This is a simplification for presentation: the simulation's food and waste are not rounded.
    - Credits, and the eaten count's carry, are presentation state. They start at zero each play session and are not saved.
  - The remaining pellets are waste.
- **Meal pellets** belong to the fish that ate that food, and only that fish chases them.
  - A fish can reach a pellet only from a valid swim position in the tank.
  - Mid-water fish don't eat food that has settled, or food that has sunk more than 35% of the swim height below their height band. Bottom feeders also take food from the substrate and from aquascape items.
  - If the owner can't reach a pellet, or gives up after chasing it for 8 s, the pellet goes to the nearest other fish that can reach it. This happens at most twice.
  - After that, or if no fish can reach it, the pellet is removed and counted as **eaten unseen**. The same happens to a meal pellet still uneaten at 120 s.
  - A meal pellet never fades as waste: the simulation counted that food as eaten.
- **Waste pellets** stand for food the simulation left uneaten, which it has already added to the particulates. No fish eats them. They sink, settle on the substrate, aquascape items or pipes, and fade 30 s after settling, or at 120 s if they never settle.
- **Too much food at once:**
  - At most 120 pellets are in the tank at once (the instance pool). When the tank is full, meal pellets push out the oldest waste pellets.
  - Other pellets wait in a queue of up to 480 and drop as room frees up, meal pellets first. Waste pellets drop only into free room.
  - When the queue is also full, a meal pellet replaces the newest queued waste pellet.
  - Pellets that still find no room aren't shown, and the game logs a warning.
- **Unknown fish:** a meal pellet of a fish that isn't shown goes to the nearest fish that can reach it.
- All of this is deterministic for the same fish ids and frame times.

## 7. Reference behaviour (from `Aquaria.Sim.Scenario.NewTankCycle`, default tuning)
The setup is a new 250 L tank with a new compact canister filter and 10 × 2 g fish fed 400 mg daily, with no water changes and no maintenance.

| Result | Value |
|---|---|
| Ammonia peak | 0.81 mg N/L on day 14 (≈ 1.0 mg/L as NH3) |
| Nitrite peak | 1.64 mg N/L on day 27 (≈ 5.4 mg/L as NO2) |
| Day 75 chemistry | ammonia 0.02 and nitrite 0.04 mg N/L (cycled); nitrate 6.0 mg N/L and rising |
| Lowest dissolved oxygen | 7.5 mg/L |
| Day 75 filter | sponge **fully clogged**: flow 70 L/h, clarity 36% |

The clogging is intended. Inert waste builds up without maintenance, giving a diagnosable "clogged filter" situation after about 7 weeks.

### 7.1 The M2 slice tank (from the `Aquaria.Scenario.*` tests, default tuning)
The setup is the startup map's tank as the game builds it:
- 226.8 L at 25 °C, pH 7.2 and KH 1 dKH: soft water (M10; until then a fixed pH 6.8).
- 20 fish, 60 g in total.
- An established compact canister: sponge 40 and rings 400 mg N/day of bacteria, sponge debris capacity 4000 mg.
- The Feed command four times a day (08:00, 12:00, 16:00 and 20:00 on the game's clock, which starts at 09:00), 300 mg each, which is the full daily ration. Fish eat all of it.
- A 25% water change every week, at the start of days 6, 13, 20 and 27. Until M10 feeding alone was the kept routine; since the pH follows the KH, soft water left without water changes runs out of KH within weeks (§7.3).
- No other maintenance.

Design intent for this tank: when kept properly it reads "zero" ammonia and nitrite, meaning below 0.25 mg/L (the first step above zero on typical hobby test kits). Oxygen stays above 5 mg/L. The pH stays within every species' range and the KH out of caution (M10). Mistakes show up as numbers on that same scale.

| Situation | Result |
|---|---|
| Kept for 30 days | Ammonia peaks at 0.054 mg/L (as NH3) and nitrite at 0.13 mg/L (as NO2); the lowest oxygen is 5.76 mg/L, just before the light comes on, with the sponge clogged. Nitrate reaches 18 mg/L (as NO3) by day 30 and keeps rising slowly (19 without plants; 31 with neither plants nor water changes). |
| Kept for 30 days: pH and KH (M10) | pH 6.78–7.46, within every species' range (6.0–7.5); KH 0.71–1.05 dKH (§7.3). |
| Kept for 30 days: the sponge | 49% clogged on day 10, 83% on day 21, full by day 30; flow falls from 700 to 70 L/h. The full sponge stops capturing particulates, so clarity drops to 66% on day 30 while ammonia and nitrite stay safe. |
| Kept for 30 days: algae (M8) | A light film covers 4% of the glass on day 21 and 10% on day 30; floating algae leave the water clear. |
| Filter unpowered for 3 days | Ammonia reaches 0.68 mg/L as NH3, 19× the powered tank's peak. No nitrification and no capture: clarity falls to 51%. Oxygen is lower without surface agitation, and CO2 builds up (3.1–3.4 mg/L). Bacteria fade slowly (97% left). |
| Power back on | Ammonia is safe again within a day. Nitrite peaks at 0.56 mg/L 0.4 days later and is safe again within a day. |
| Gentle sponge rinse on day 30 | Flow goes back to 644 L/h and bacteria stay at 82–83%. No ammonia or nitrite spike, and the water is 98% clear within a day. |
| Tap-water rinse of the rings on day 30 | Filter bacteria drop to 39%. Nitrite rises to 0.29 mg/L, visible on a test kit, and ammonia to 0.11 mg/L (2.0× the untouched tank's). |

The figures are with the slice's 12 plants (M7), planted full-grown and never trimmed: plants take up nitrogen, add oxygen by day and use it at night, take CO2 in the light (M10), and their shed leaves rot into ammonia. Since M10, short of CO2, they grow at about half to two-thirds of their best rate, so nitrate is about a tenth lower than without them (a quarter before). Until M7 the feedings counted hours from the start of the game rather than the clock; on the clock they fall in the light hours, when plants take up the ammonia they release.

**Algae (M8, from `Aquaria.Scenario.SliceTankAlgae`).** The same tank, fed, given its weekly water change or none as stated, and otherwise untouched. Since M10 the runs without water changes dose buffer whenever the KH falls below 0.75 dKH, so their pH holds and only the nitrate differs (without it their KH would run out, §7.3):

| Situation | Result |
|---|---|
| Planted (the slice), no water changes | Nitrate 31 mg/L on day 30. Glass film 16% on day 30; floating algae 99% clear. |
| Planted, the weekly 25% water change (as kept) | Glass film 10% on day 30. |
| No plants, no water changes | Nitrate 34 mg/L on day 30. Glass film 28% on day 21 (scrub advised from 25%) and 75% on day 30. Floating algae take over once nitrate is high: the water is 96% clear of algae on day 30, 77% on day 45 and 29% on day 60 (green water). |
| No plants, the weekly 25% water change | Nitrate 19 mg/L on day 30 and 27 on day 60. Glass film 61% on day 30, but the water never turns green (95% clear of algae on day 60). |
| Recovering from day 60 (green, no plants): replant, rinse the sponge, scrub, and change 50% of the water every week | Floating algae fall from 56% clear to 96% clear in 21 days. Young plants hold the film back less than full-grown ones, so the glass needs scrubbing again (10% → 50% in 21 days), and the sponge clogs again within a week on the scrubbed film and the dead floating algae. |
| Scrubbing the day-30 bare tank (75% coated) | 460 mg of algae come loose and clarity falls from 61% to 40%. With the sponge rinsed, the water is 95% clear six hours later; with a full sponge, it stays at 43%. |

The intent: a planted, fed tank grows a little film that a scrub every few weeks keeps down; a bare tank with rising nitrate grows algae fast, and green water is the late sign of nitrogen left to build up. Water changes alone keep the water clear but not the glass; plants are what slow the film.

### 7.2 Fish health (M9, default tuning)
| Situation | Result |
|---|---|
| The slice tank kept for 30 days (all §7.1 runs, with or without plants, also the 60-day bare tank turning green) | No fish dies; health stays at 1.00. Stress stays at 0 when kept, and reaches 0.17 in the bare tank by day 60 as nitrate passes 40 mg/L: below the recovery threshold, so it does no harm. |
| Slice filter unpowered for 3 days | Ammonia reaches 0.68 mg/L as NH3; at pH 7.0–7.3 that is about 0.3 mg/L of effective ammonia, so stress reaches 0.06 and no fish is harmed. |
| The slice fed for 6 weeks without water changes (§7.3) | The KH runs out and the pH falls below 6; the first fish is harmed on day 28 and all 20 die by day 35. |
| A new tank cycling with 10 fish, left alone (`Aquaria.Sim.Scenario.NewTankSyndrome`) | All 10 fish die of ammonia poisoning between days 10.0 and 10.9, as ammonia nears its day-14 peak (0.81 mg N/L, about 1.0 mg/L as NH3, at pH 7.2–7.8: the test tank's water is 2 dKH). |
| The same tank, with a 50% water change on any day a test reads ammonia or nitrite at 0.25 mg/L or more | No fish dies and none loses health, at the cost of 49 water changes in 60 days: fish-in cycling is hard work, which is why the slice's filter starts established. |
| A group of 6, never fed (`Aquaria.Sim.Scenario.Starvation`) | Lowest health 0.57 on day 3; the first fish starves on day 6. |

The intent: a kept tank never harms its fish, a filter outage of a few days is a warning rather than a massacre, and the classic beginner's mistakes (a new tank stocked at once, fish left unfed, water never changed) kill fish on a timescale the player can see coming in the fish panel and the water readings.

### 7.3 pH, KH and CO2 (M10, default tuning)
| Situation | Result |
|---|---|
| The slice kept for 30 days (`Aquaria.Scenario.SliceTankThirtyDays`) | pH 6.78–7.46: lowest at dawn, highest in the afternoon, when the plants have taken CO2 all day. KH 0.71–1.05 dKH: the bacteria use about 0.03 dKH a day and each weekly change brings back about a quarter of the gap to the source water's 2 dKH. Free CO2 1.8–4.3 mg/L at the start of the day, rising as the sponge clogs and the outflow moves the surface less. |
| The slice fed without water changes (`Aquaria.Scenario.SliceTankNoWaterChanges`) | KH below 0.5 dKH (caution) on day 12 and below 0.25 (danger) on day 17; pH 6.74 on day 14, 6.06 on day 21 and below 6.0 (the corydoras' and gouramis' limit) on day 22. Nitrification slows in the acid water, so ammonia and nitrite climb (0.52 and 0.64 mg/L on day 24). The first fish is harmed on day 28 and all 20 die by day 35; the rotting bodies take the oxygen down to 1 mg/L. The pH bottoms out at 5.15: the stalled bacteria cannot acidify the water much further. The water panel warns 16 days before any fish is harmed. |
| Rescued at the KH warning (day 12): a 25% water change and one buffer dose, then the weekly change | KH 0.48 → 1.36 dKH, then never below 0.89; pH 6.86–7.54, the buffer's extra KH lifting the afternoon pH just past the neons' and gouramis' 7.5 (caution at most); no fish harmed. |
| A planted test tank over a day (`Aquaria.Sim.Carbonate.DayNightSwing`) | pH 7.71 when the light comes on, 7.82 when it goes off (CO2 1.36 → 1.07 mg/L), 7.71 again at the next lights-on. |
| Very soft water (KH 0.5), 10 fish, 60 days (`Aquaria.Sim.Scenario.OldTankSyndrome`) | Left alone, the KH is gone by day 34 and the pH settles at 5.96, nitrifying half as much as the kept tank in the last week (73 against 140 mg N), so ammonia reaches 1.58 mg/L. With a 30% water change every week, the KH never falls below 0.42 and the pH below 7.02. |
| Ten days of a stocked, planted tank (`Aquaria.Sim.Carbonate.ProtonAndCarbonBalance`) | With and without algae, the alkalinity change matches the nitrogen cycle's protons (algae uptake included) to 2e-10 mg every day, and the inorganic carbon matches respiration − fixation + exchange to 1e-10 mg. |

**Balancing note (M10).**
- With the old pH 7 ammonia reference, the first M10 slice (pH 7.2–7.9) made ammonia about three times as harmful as before; `NewTankSyndrome` fish died by day 3.3, and daily water changes no longer saved them. The reference moved to pH 7.5 (§5 step 1).
- With plants taking unlimited carbon, the planted slice's afternoon pH reached 8.8 and killed the neons. The plant CO2 factor (§5 step 3) fixed that; its half-saturation was then swept with the room's CO2 and the source water's KH (kept slice, 30 days):

| Plant CO2 half-saturation | Air CO2 | Source KH | Kept pH | Lowest KH | Plant mass in 30 days | Glass film, day 30 | KH warning, fed only |
|---|---|---|---|---|---|---|---|
| 0.5 mg/L | 800 ppm | 2.0 dKH | 6.82–7.67 | 0.77 | +22% | 8% | day 13 |
| 1.5 mg/L | 800 ppm | 2.0 dKH | 6.79–7.50 | 0.72 | +14% | 10% | day 12 |
| **2.0 mg/L (chosen)** | 800 ppm | 2.0 dKH | 6.78–7.46 | 0.71 | not swept | 10% | day 12 |
| 3.0 mg/L | 800 ppm | 2.0 dKH | 6.76–7.41 | 0.68 | +7% | 11% | day 12 |
| 1.5 mg/L | 1000 ppm | 1.5 dKH | 6.55–7.37 | 0.45 | +15% | 9% | day 13 |

- 2.0 mg/L keeps the afternoon pH under the neons' 7.5 with margin and is the low end of published values; plants still grow visibly. Lower source KH or more CO2 in the room lower the pH as well, but bring the kept tank's KH into caution (0.40–0.49 dKH at a source KH of 1.5).
- The neon tetra's tolerated pH was raised from 7.0 to 7.5 (captive-bred neons are commonly kept to 7.5; `Data/species.json` notes it): soft water at air equilibrium sits near pH 7.2–7.5, so a limit of 7.0 would have put the slice's own fish in caution every afternoon.
- The room's CO2 is 800 ppm (an occupied room; outdoor air is about 420): it is the floor the surface exchange pulls the water toward.

### 7.4 Filter media and tannins (M11, default tuning)
Figures come from `Aquaria.Scenario.SliceTankTannins`: the slice kept with its weekly water change and the sponge rinsed every two weeks. They also come from `Aquaria.Sim.Scenario.ZeoliteInANewTank` and `Aquaria.Sim.ChemicalMedia.ZeoliteNitrogenAndProtons`. "Tint" is the share of light the dissolved organics let through.

| Situation | Result |
|---|---|
| The slice as started: soaked driftwood (338 mg of tannins left, 3% a day) and fresh carbon | Organics never above 0.01 mg/L, tint 100% for 30 days. The carbon is 34% used on day 30, so it lasts about three months. |
| New driftwood (6750 mg: 3000 mg × 1.5²), no chemical slot | Tinted below the hazy 85% from day 5, at its deepest 68% on day 27 (9.5 mg/L of organics, just before a weekly water change), and 76.5% on day 42 as the wood runs down. The water panel names the yellow-brown tint. No fish is harmed. |
| New driftwood, the carbon left in | The carbon holds the water at 99.7% or better for a week. It is used up on day 12; the tint falls below 85% around day 21 and reaches 79% on day 42. Once the water looks hazy, the panel says to replace the used-up carbon. |
| New driftwood, the carbon replaced when used up | Two replacements in six weeks, the first on day 12. The tint never falls below 95%. |
| A new tank, 14 days, with and without zeolite (`ZeoliteInANewTank`; a 3000 mg N test zeolite that does not fill, ten times the slice's) | Without zeolite, ammonia peaks at 0.61 mg N/L and the ammonia bacteria reach 15% maturity. With zeolite, which takes up 209 mg N, ammonia stays at 0.006 mg N/L and the bacteria barely start: the cycle waits until the zeolite is used up. The slice's 300 mg N zeolite would be used up in about three weeks of that tank's ammonia. |
| Zeolite in a stocked tank, replaced on day 5 (`ZeoliteNitrogenAndProtons`) | It takes up 144.8 mg N in 10 days (69.4 mg held when replaced, leaving with it). Nitrogen balances to 1e-11 mg N a day and the alkalinity to 2e-10 mg CaCO3. |

**Balancing note (M11).**
- Activated carbon's 2000 mg is about two weeks of new driftwood's tannins. With soaked wood it lasts about three months. The care notes say so: replacing carbon is a recurring task only for a tank with new wood.
- The slice's driftwood starts soaked (`InitialTanninFraction` 0.05), so the slice opens with clear water. New driftwood placed in construction mode starts with all its tannins: placing it is the player's choice, and it teaches the tint, the carbon and its replacement.
- The tint scale (25 mg/L for 37% transmission) makes new driftwood visibly tint a 227 L tank without carbon (68% at worst) without turning it black.

**Balancing note (M2).** The first slice content had 15 + 120 mg N/day of bacteria and 2000 mg of sponge capacity.
- With that content, the established slice tank settled at 0.32 mg/L ammonia and 0.83 mg/L nitrite, which reads like a tank that is still cycling.
- The sponge also clogged completely in 11 days.
- A sweep over the bacteria capacity chose 40 + 400:

| Bacteria (sponge + rings) | Peak NH3 / NO2 when kept | NH3 / NO2 after a tap-water rinse |
|---|---|---|
| 15 + 120 | 0.32 / 0.83 | 0.71 / 1.08 |
| 25 + 250 | 0.11 / 0.26 | 0.29 / 0.64 |
| 40 + 400 (chosen) | 0.065 / 0.16 | 0.16 / 0.40 |
| 50 + 550 | 0.058 / 0.15 | 0.11 / 0.28 |

- At 40 + 400, the kept tank reads zero with margin, and mishandling the media still shows.
- Above about 550, the kept readings are limited by the low flow through a clogged sponge rather than by the bacteria, and a tap-water rinse barely shows.
- A second sweep over the sponge's debris capacity chose 4000 mg:

| Sponge debris capacity | 50% clogged | Full | Clarity on day 30 |
|---|---|---|---|
| 2000 mg | day 5 | day 11 | 11% |
| 3000 mg | day 7 | day 19 | 26% |
| 4000 mg (chosen) | day 11 | day 27 | 64% |
| 5000 mg | day 14 | day 35 | 96% |

- 4000 mg gives a rinse rhythm of about 2–3 weeks.

**Balancing note (M7).** Shed plant leaves first became suspended particulates, like uneaten food. With 12 plants shedding, the sponge clogged 95% by day 10 and fully by day 14, and clarity fell to 31% on day 14 and 0% on day 30. Fallen leaves in a real tank mostly settle and rot where they land, so shed leaves now settle on the substrate as plant litter that rots into ammonia (§5, steps 2 and 3) and never reaches the filter. The sponge's rhythm (49% on day 10, full by day 30) and clarity (65% on day 30) are then close to the plant-less tank's again.

### 7.5 Heat (M12, default tuning)
Figures come from `Aquaria.Scenario.SliceTankHeater`: the slice (227 L, heat loss 14.7 W/K, a room of 21 ± 2 °C, the 200 W heater set to 25 °C, the 10 W filter pump) kept as in §7.1. Unit figures come from `Aquaria.Sim.Heat.*`.

| Situation | Result |
|---|---|
| Heater on, 3 days | The water stays at 24.75–25.26 °C, its switching band. The heater heats 26.9% of the time and uses 1.29 kWh a day; the equipment panel's estimate is 1.29 kWh and 26.9% (53.8 W on average, 83.2 W at the coldest hour, 04:00). No fish is stressed. |
| Heater switched off, 2 days | The water is below the pearl gouramis' 24 °C within a day (21.99 °C after one day) and near the room after two (21.20 °C at 09:00; it settles around 21.3 °C, the pump's 5 W of heat keeping it a third of a degree above the room's mean). The gouramis are harmed once their stress passes the harm threshold, about 2 °C below their range: their lowest health is 0.95 after two days. Neons (from 20 °C) are not harmed. The water panel says to switch the heater on. |
| Switched on again, 3 days | The water is back at 25.12 °C within a day. Stress lags, so the gouramis go on losing health for some hours (lowest 0.90); they are fully healthy again by the third day. |
| Thermal time constant | 17.9 h for the slice: the water closes 63% of a gap to where it is heading in that time, so a switched-off heater or a new setpoint takes most of a day to show. |

**Balancing note (M12).**
- The heat-loss coefficients (glass 6, surface 8, floor 2 W/(m² K)) are approximate figures for a covered glass tank in still room air. They make the slice's 200 W heater comfortably strong (83 W needed at the coldest hour) and a 50 W heater visibly too weak, as the equipment's descriptions say. A 100 W heater holds the slice through the night with a small margin.
- The room's ± 2 °C swing keeps a heater's duty changing over the day, so the panel's "heats about 27% of the time" is an average the player can check against the status line.
- The heater's switching band (0.5 °C) is the water's visible wobble; the fish's tolerance ranges are several degrees wide, so a working heater never stresses them.

### 7.6 Light and air (M13, default tuning)
Figures come from `Aquaria.Sim.LightAir.AirRaisesOxygenAndDrivesOutCo2` and `Aquaria.Sim.Scenario.AirPumpDayAndNight`. The second is a 250 L test tank with one light (intensity 1, on 10:00–20:00), a 250 L/h filter, 30 fish of 4 g, 10 mg/L of nitrate (as NO3), four plants at 60% and a 150 L/h, 4 W air pump, settled for a day and then kept for two.

| Situation | Result |
|---|---|
| A dark, stocked tank short of oxygen (4 mg/L), 6 h | O2 7.52 mg/L without air, 8.04 with the pump running; CO2 1.88 mg/L without, 1.39 with; pH 7.57 without, 7.70 with. |
| The planted tank, pump off | Lowest O2 7.20 mg/L (just before the light comes on); free CO2 in the light 2.33 mg/L on average; the plants grow 240 mg in two days. |
| Pump at night (while the lights are off) | Lowest O2 7.70 mg/L; CO2 in the light 1.85 mg/L; plants grow 203 mg; 112 Wh in two days (14 h a day). |
| Pump always on | Lowest O2 7.83 mg/L; CO2 in the light 1.55 mg/L; plants grow 175 mg; 192 Wh in two days. |

**Balancing note (M13).**
- `AirReaerationPerAirTurnover` (0.5 an hour per tank volume of air an hour) gives the slice's 150 L/h pump in its 227 L tank 0.33 an hour of exchange, against 0.36 from the surface and the 700 L/h filter at full flow: about 90% faster while it runs, and more as the sponge clogs (the equipment panel shows the figure). It is a gameplay figure, not a measured bubble model.
- Running the pump at night gives most of the oxygen that running it all the time gives (the night is when oxygen runs lowest) while leaving the plants more of their CO2 by day. That is the trade the panel explains: always on is the most oxygen, at night is the planted-tank choice. The night's aeration still lowers the morning's CO2, so plants grow a little less than with no air pump.
- A light day longer than `LongPhotoperiodHours` (10 h) is flagged as feeding algae (the algae panel's driver and advice): algae grow only while the light is on, so a longer day is more growth for them, and the plants are already near their best by then.

### 7.7 Filter types (M14, default tuning)
Figures come from `Aquaria.Sim.FilterTypes.*` and `Aquaria.Sim.Scenario.FilterSwapKeepsTheCycle`.

| Situation | Result |
|---|---|
| A dark 100 L tank at 4 mg/L of oxygen, one hour with a filter's return stirring the surface | O2 4.72 mg/L at agitation 0.5 (a sponge filter), 5.17 at 1 (a canister's nozzle), 5.91 at 2 (a waterfall). |
| A 100 L tank at 0.1 mg N/L of ammonia with a mature sponge filter, 12 h | 0.025 mg N/L left with the air pump (120 L/h) running; 0.100 with it off: without air the bacteria get no water. |
| A stocked 200 L tank (25 fish of 4 g) swaps its mature canister for a hang-on-back, 4 days | Peak ammonia 0.009 mg N/L and nitrite 0.009 with the bacteria moved (0.006 and 0.006 before the swap); 0.105 mg N/L of ammonia with new media and no bacteria, and climbing: a new cycle with fish in the tank (nitrite rises later). |
| A 100 L tank (12 fish of 3 g) on a mature sponge filter, 2 days | Peak ammonia 0.005 mg N/L with the air pump always on; 0.014 with it on at night only: by day the filter stands still. |

**Balancing note (M14).**
- `SurfaceAgitation` scales the filter's part of the gas exchange, not its flow: a waterfall return brings in more oxygen and drives out more of the plants' CO2 at the same turnover. The values (canister 1, internal 1.2, hang-on-back 2, sponge 0.5) are gameplay figures, not measurements.
- A sponge filter's lift (1.5 L of water per litre of air) is in the range air-lift filters are quoted at; it makes the slice's 150 L/h pump move 225 L/h, about one tank volume an hour, which the slice's 227 L stocking can live with. It is the quiet, cheap choice with no pump of its own (its power is the air pump's, 4 W), but it filters only while the air runs: the equipment panel warns when its pump is off or runs only at night.
- Moving the bacteria with the media keeps a swap from crashing a cycled tank, so the player can change filter types freely once the tank is mature; the panel names what does not fit and how mature the new media start.
- The explanations judge a filter's clogging and wear against the flow its drive allows (`FAquariaFiltration::GetDrivenFlowLph`), not its maximum. A sponge filter on little air is not clogged: the small 60 L/h air pump lifts 90 of the test sponge filter's 300 L/h, and its card says it runs on the air it gets. The water panel asks for more air when the air lifts less than half the filter's maximum, and for air all the time (never night-only air) when the pump is off or runs at night only. A rinse is advised only when clogging holds the flow back.
- The air pump's "the surface trades gas about N% faster" figure counts a sponge filter's flow at the pump's air while it runs and none without it (`FAquariaTankSimulator::GetGasExchangePerHourAtAirflow`), so it does not change with whether the pump runs at the moment. Each air pump swap also says how much water the other pump would lift through the sponge filter.

### 7.8 Automatic feeder (M15)
The feeder adds no new process: each feeding is the player's Feed at its hour. `Aquaria.Sim.Feeder.FeedsAsThePlayerDoes` checks that a tank fed by the feeder at 10:00 is identical, to the bit, to one fed the same portion by hand at that moment, and `Aquaria.Sim.Feeder.FeedsOnceAtEachHour` that steps of 7 s to an hour give each feeding exactly once a day.

Arithmetic, not a run: the slice's compact feeder (10 g hopper, 300 mg at 11:00 and 18:00, switched off at the start) holds 16 days of food at its default schedule; the large one (30 g) at 600 mg twice a day holds 25.

**Balancing note (M15).**
- The equipment panel compares the feeder's daily food with what the fish eat in a day (2% of their body mass, `DailyRationFractionOfBodyMass`) and warns above 125% (`AquariaEquipmentView::OverfeedingShare`, a gameplay rule): the fish cannot eat more than their appetite, and what they leave becomes particulates and then ammonia. It is not a warning below 100%: hungry fish are only stressed from hunger 0.8 (§5 step 1).
- The hopper is low below 3 days of food (`LowHopperDays`) on the card, and a warning below a day, so a player who looks in once a game day is warned in time. A feeding missed with the hopper empty is said in the HUD's feedback.
- The water panel's "feed less" advice names the feeder while it feeds (lower its portion or remove a feeding), and asks for it to be switched off where the advice is to stop feeding: feeding by hand less does nothing while the feeder keeps feeding.

### 7.9 Equipment wear (M16, placeholder lives)
Wear is deterministic: a part fails when its life is used up, never at random, so the panels can say how long it has left. The lives are content (`Data/filter_models.json`, `Data/equipment.json`); the days below are arithmetic from them, and `Aquaria.Sim.Wear.Step` checks the rates and failures on short test lives.

| Part | Life (placeholder) | At this use | Lasts |
|---|---|---|---|
| Compact canister's pump | 2160 h running | all day, clean media | 90 days (45 with its media fully clogged) |
| Internal and hang-on-back filters' pumps | 1440 h running | all day, clean media | 60 days (30 fully clogged) |
| Sponge filter | none | | its air pump wears instead |
| Heaters (50–300 W) | 1440 h switched on | switched on, heating or resting | 60 days |
| Air pumps | 1440 h running | always; at night with the slice's 10 h light day | 60 days; about 102 days |
| Compact feeder's drum | 120 feedings | twice a day | 60 days |
| Large feeder's drum | 180 feedings | twice a day | 90 days |

What wear does:
- **A filter's pump** gives 1 − 0.4 × (1 − condition)² of its flow (`GetWornPumpFactor`): 97.5% at condition 0.75, 90% at 0.5, 77.5% at 0.25 (the service point), 67.6% at 0.1 and 60% just before it fails. A failed pump moves no water: the filter does no mechanical, biological or chemical work, as when it is switched off, though it still draws its power.
- **An air pump's** air follows the same curve (`GetEffectiveAirflowLph`), for the surface's gas exchange and for a sponge filter's lift. A failed one still runs and draws its power but pushes no air.
- **A heater** works fully until its thermostat fails, then fails off: it no longer heats or draws power, and the water drifts towards the room.
- **A feeder's drum** gives full portions until it jams, then misses every feeding (§5 step 0) until it is cleaned.

**Balancing note (M16).**
- The lives are far shorter than real equipment's (an impeller or a diaphragm lasts years), so that maintenance comes up within a game's first months. They are placeholders, to be tuned with the economy (Phase 5), when a service will cost something.
- The service point (25% condition, `ServiceSoonCondition`) gives the card's caution and the HUD's warning with a quarter of the life left: about 22 days for the canister's pump at all-day use, 15 for a heater, 30 feedings for the compact feeder.
- The flow loss is squared so that it shows late: a player who services at the warning never loses more than 22.5% of the flow. The filter card's pump row gives the flow the wear leaves once it costs half a percent; where the flow is reduced and the pump costs 5% or more, the card's status blames the pump (clogging first).
- A clogged filter wears its pump up to twice as fast (`CloggedExtraWear`): rinsing the sponge also spares the pump. Servicing the pump touches no media, so no bacteria are lost.
- A failed heater, air pump or filter pump is the equipment panel's or the filtration panel's Danger, and the water panel's advice names it where it explains the water (no heat, no air for the oxygen or the pH, no flow for the ammonia).

### 7.10 Economy (M17, placeholder values)
The player has one wallet of coins and one reputation, shared by every tank (`FAquariaEconomyState`, `AquariaEconomy.h`). Coins are earned by keeping the tanks well, and spent on equipment, media, services and supplies (§7.11, M18).

- **Care, step by step.** After each fixed step, the host (`FAquariaSimulation::RunSteps`, `AquariaEconomy::TallyStep`) scores the tank as it stands at the step's end. It adds each score, weighted by the step's length, to the tank's tally of the game day:
  - water: the chemistry band the water panel shows (§8.1, against the species with living fish in the tank, or the default ranges with none). Good scores 1, Caution 0.5 (`CautionWaterScore`) and Danger 0; Unknown counts as Caution;
  - fish: the living fish's mean of health × (1 − 0.5 × stress) (`StressWeight`), or 0 with no living fish;
  - deaths: the fish that died in the step.

  A step belongs to the day it started in, and only its part before midnight is tallied: a long step skips the days it passes over. A step is scored when it ends with living fish in the tank, or when a fish died in it or earlier that day (M23, `StockedSeconds`): a day with a death is scored to its end, so a tank whose fish all die is not let off for the rest of the day. An empty tank's other steps are not scored.
- **A day's care** = the day's average water score × its average fish score × max(0, 1 − 0.25 × deaths) (`DeathPenaltyShare`). One death costs a quarter of the care, two halve it and four take it all.
- **Income.** At midnight each tank's day is closed and paid (`PayDay`). It earns 60 coins (`DailyIncomeBase`) × care × the share of a day it held living fish (M23; its stocked time) × the reputation's multiplier, rounded to whole coins:
  - the first day's share is 0.625 (15 h);
  - the multiplier is 0.5 + reputation / 100 (`GetReputationFactor`): ×0.5 at 0, ×0.7 at the start (20) and ×1.5 at 100.

  The wallet holds at most 10⁹ coins (`MaxFunds`).
- **Reputation** (0–100; a new game starts at 20 with 500 coins) closes 15% (`ReputationDailyRate`) of its gap to the day's care × 100 in a whole day. A partial day moves it by its stocked share. Tanks share the move (M23, `GetReputationWeight`): the days that close together each move it by the longest stocked share among them over the sum of their shares, and a tank that shares the reputation (`SharesReputation`: it holds fish, or its day is scored) but closes its day in another step counts as a whole day. So N tanks stocked all day move it by 1/N each, following their average care whatever their number, and that average is weighted by stocked time: a tank stocked for a few minutes barely counts, and does not halve the move of one kept all day. An empty tank neither earns nor moves it. Days that close in the same step are paid together (`PayDays`): each at the reputation before any of them, which then moves once by all of them, so the order the tanks come in changes nothing.
- **Records.** The last 14 finished days and the last 30 transactions are kept for the finance panel, and saved.

Arithmetic, not a run, for a tank kept perfectly from the start:
- Day 1 pays 60 × 0.625 × 0.7 = 26 coins, and the reputation rises from 20 to 27.5.
- Day 2 pays 60 × 0.775 = 46.5, rounded to 47, and the reputation rises to 38.4.
- After a week the reputation is about 73 (about 74 coins a day). After two weeks it is about 91 (about 85 coins a day).

`Aquaria.Sim.Economy.DayClosesAtMidnight` checks the tally and payout on a cycled, stocked test tank, and `Aquaria.World.Economy` checks a day paid in the game.

**Balancing note (M17).**
- Every value is a placeholder: the daily base, the death penalty, the reputation's rate and the multiplier's range. M18's prices are set against them (§7.11); both are to be balanced in playtests.
- The care is built from the water's band, not its exact readings. A tank in Caution all day earns half, which rewards fixing what the water panel names.
- A tank with no fish earns nothing. Since M23 it does not move the reputation either: an empty tank, such as a new one cycling, is not scored at all, so buying one costs only its price.
- Income does not depend on how many fish a tank holds, their species or the aquascape. That is deliberate for now: objectives (M19) and content (M21) will reward those.

### 7.11 Spending (M18, placeholder prices)
Coins buy what the tanks need. Every price is content, in whole coins: the definitions' `PriceCoins` and `ServiceCoins`, and the equipment catalog's supplies (`FoodCoinsPerGram`, `BufferDoseCoins`), imported from `Data/equipment.json`, `filter_models.json` and `filter_media.json`.

- **What costs coins:**
  - a swap (heater, light, air pump, feeder or filter): the new model's full price. The old part is not sold back;
  - fresh media: a medium swapped in, or replaced with a fresh one of its kind (the Replace cleaning method), at that medium's price;
  - a service, at the model's `ServiceCoins`: a new impeller for a filter's pump, a new heater of the model (so it costs what the heater does) or a new diaphragm for an air pump. Cleaning a feeder's drum is free, and a light does not wear;
  - feeder food: a refill pays for the food it adds at `FoodCoinsPerGram`, rounded up to whole coins (`UAquariaEquipmentCatalog::GetRefillCoins`);
  - a dose of buffer, at `BufferDoseCoins`.
- **Free:** feeding by hand, water changes, rinsing media, trimming plants, scrubbing the glass, taking out dead fish, the equipment's settings, and the aquascape until purchasing (M21).
- **Paying** (`FAquariaSimulation::Buy`):
  1. The charge must be valid: whole coins from 0 to a million (`MaxPriceCoins`), of the Purchase, Service or Supplies kind, for a registered tank.
  2. The funds must cover it (`AquariaEconomy::CanAfford`); there is no debt.
  3. The action runs. Only if it succeeds are the coins taken (`AquariaEconomy::Spend`) and the transaction recorded, at the tank's game time.

  A free action is never recorded.
- **In the game:** each button shows its price on its label and in its tooltip, and what the funds do not cover is greyed out, its tooltip saying how many coins there are. The feedback line says what was paid, or why an action was refused. The finance panel lists the spending with the income.
- **Against the income** (§7.10): a new game has 500 coins, and a well-kept tank earns about 26 on day 1 and 47 on day 2.
  - Heaters cost 25 to 50, lights 40 to 160, air pumps 20 and 35, feeders 30 and 50, and the filters 15 (sponge) to 120 (canister).
  - Media cost 3 to 12, a filter pump's service 8 to 15 and an air pump's 6 to 9.
  - Filling the compact feeder from empty (10 g) costs 4 coins, and a dose of buffer 3.

  The intent is that supplies and services cost little next to a kept tank's income, and a larger swap takes a few days of good keeping. That is the prices' design, not a measured run: they are to be tuned in playtests.

`Aquaria.Sim.Economy.Spend` and `Aquaria.Sim.Economy.Buy` check the paying, and `Aquaria.World.Spending` every charge in the game.

### 7.12 Objectives (M19, placeholder targets and rewards)
Objectives give the player goals beyond the daily income. Each one is content (`Data/objectives.json`, imported as `UAquariaObjectiveDefinition` assets in a catalog the tank setup names). Its spec (`FAquariaObjectiveSpec`) holds an id, a kind with that kind's values, the objectives it requires, and a reward. The simulation checks the condition (`AquariaObjectives`, in `AquariaSim`); no condition is written in code for one objective.

- **Kinds** (`EAquariaObjectiveKind`), each checked against one tank:
  - **SteadyWater:** the water's chemistry band (§8.1, against the species with living fish, as the water panel judges it) is Safe;
  - **NitrogenCycle:** every filter's bacteria at `MinBioMaturity` or more (the weakest filter decides), with ammonia and nitrite Safe;
  - **SchoolKept:** a species that needs a group (`SocialGroupMinimum` of 2 or more) kept with at least its group, each of its living fish at `MinHealth` or more. The tank's best such species counts;
  - **PlantedCommunity:** `MinPlants` plants grown to `MinPlantFullness` or more, and `MinSpecies` species of living fish, with the water Safe;
  - **ClearWater:** clarity Safe, with every filter's bacteria at `MinBioMaturity` or more;
  - **ClearedClog:** a filter's mechanical media clogged to `ClogLoadFraction` or more, then cleaned to `CleanLoadFraction` or less while every one of that filter's media that holds bacteria keeps `MinBioMaturity` or more (`GetWeakestMediaMaturity`: the whole filter's maturity, weighted by capacity, would hide a sponge rinsed under the tap beside well-colonized rings). The most loaded filter is watched once it clogs. The watch is lost, and waits for the next clog, if that filter is removed or is cleaned with a medium's bacteria below the minimum (a tap-water rinse or new media for any of them);
  - **CareDays:** `Days` finished days in a row of one tank, each with care (§7.10) at `MinCare` or more. Days are counted from when the objective opens, and a poorer day starts the count again;
  - **Reputation:** the reputation at `MinReputation` or more.
- **Holds.** The first five kinds must hold for `HoldHours` without a break. Each step adds its length to the tank's streak while the condition is met, and any step that misses it starts the streak again from 0. Time is checked at each step's end, like the care score (§7.10). ClearedClog, CareDays and Reputation complete as soon as they are met.
- **Order.** An objective opens once every objective it `Requires` is complete; the catalog's validation refuses unknown requirements and cycles. After each step, and after the day is paid (so a CareDays objective sees the day that just closed), the host checks each open objective for each tank, in catalog order. An objective that a completion opens during that pass counts from the next step (`IsOpenInPass`), so neither the catalog's order nor the tanks' changes what completes when. With no objectives set, the tanks' streaks are left as they are.
- **Completion** is the player's, not a tank's: the first tank to achieve an objective completes it (`FAquariaProgressionState`, which records the tank, the game time and the day). It pays its reward once:
  - coins, whole, up to the wallet's bound, recorded as a Reward transaction under the objective's label;
  - reputation, within 0–100. Like the rest of the reputation, it then drifts toward the tanks' care (§7.10).
- **Streaks are the tank's.** Each tank keeps its progress toward the open objectives (`FAquariaObjectiveStreak`: the time held, the clogged filter it watches, the days in a row). A completed objective's streaks are dropped.
- **In the game:**
  - the Goals chip in the status strip ("Goals 3/9") and the Goals panel. The panel shows each open objective's conditions as they stand in the tank in view (from the same check that completes it), its progress, a hint and its reward; the locked objectives with what they wait for; and the completed ones, newest first, with their day and reward;
  - the feedback line announces a completion and what it paid.

**The slice's objectives** (`Data/objectives.json`; nine, all placeholders), measured by `Aquaria.Scenario.SliceTankObjectives`. The run keeps the startup tank for 28 days as the other scenarios do: four feedings a day and a quarter of the water every week. The player also rinses the sponge in tank water at the start of a day once its load reaches 70%.

| Objective | Kind and target | Requires | Reward | Completed |
|---|---|---|---|---|
| A good first day | CareDays: 1 day at care 0.7 | | 40 coins, 1 reputation | 15 h (the first midnight) |
| A cycled filter | NitrogenCycle: bacteria 80%, 24 h | | 60, 2 | 24 h |
| A happy school | SchoolKept: health 80%, 24 h | | 50, 2 | 24 h |
| Crystal-clear water | ClearWater: bacteria 70%, 48 h | | 60, 2 | 48 h |
| A planted community | PlantedCommunity: 4 plants at 60%, 2 species, 72 h | | 100, 3 | 72 h |
| A steady week | SteadyWater: 168 h | A cycled filter | 150, 4 | 192 h (day 9: a week from the step after the cycle) |
| A week of good care | CareDays: 7 days at care 0.8 | A good first day | 150, 4 | 183 h (the end of day 8: days 2 to 8) |
| A gentle clean | ClearedClog: load 60% then 20%, bacteria 50% | | 80, 3 | 408 h (day 18, after the first rinse) |
| A trusted keeper | Reputation: 90 | A steady week | 200 | 207 h (day 10) |

The slice starts with a cycled filter, so the early goals arrive in the first days and teach the panels. The weeks follow in the second week, and the gentle clean when the sponge first clogs. With every objective done, the kept slice has 3,640 coins after 28 days (890 of them rewards), and its reputation is at the cap (100).

**Balancing note (M19).** The targets, holds and rewards are placeholders, set against M17's income and M18's prices. The reputation goal was raised from 45 to 90 during the milestone: reputation follows care, so a kept tank passes 45 within days, and the goal was met the moment it opened. At 90 it completes a day after it opens. Rewards lift the reputation for a while. Unlocks (M20) will give completed objectives and reputation more to do.

### 7.13 Unlocks (M20, placeholder rules)
Content can ask the player to achieve something before it is offered. Each species, filter model, piece of equipment, filter medium and aquascape item has an unlock rule (`FAquariaUnlockRule`, content data in its JSON's `unlock`): a reputation (`MinReputation`, 0–100) and objectives that must be complete (`RequiredObjectives`, at most 8). A rule with neither, the default, offers the content from the start. The rules are content; the simulation only checks them (`AquariaUnlocks`, in `AquariaSim`).

- **A reputation counts once reached.** The progression keeps the highest reputation reached (`FAquariaProgressionState::PeakReputation`, 20 in a new game). The host raises it at the end of each step, after the day is paid and the objectives' rewards (§7.12), so a reward that lifts the reputation unlocks in its own step. It never falls: a later slip in reputation locks nothing again. Completed objectives stay complete, so an unlock is for good.
- **What is gated.** Buying: a locked model cannot be swapped in (filters, heaters, lights, air pumps, feeders); a locked medium of another kind cannot be put into a slot, though a fresh medium of the kind installed is always sold, so a tank is never left unable to renew its media; a locked aquascape item cannot be taken in hand in construction mode. The purchase itself refuses locked content, not just the button: the tank's swap (`AAquariaTankActor::BuySwap`) for models, the HUD's media purchase for media, and the construction component for aquascape items. Species are not bought yet (M21): their rules show in the encyclopedia now and will gate buying fish.
- **Checked content.** A rule's reputation must be within 0–100, and each required objective must name an objective (`objective.*`), at most once. A tank's setup is refused when content it offers needs an objective its objective catalog lacks: that content could never unlock. A setup with no objective catalog is only warned, since the objectives are the player's and another tank's catalog may offer them. Starting content a new game has not unlocked is allowed, with a warning, as is a stocked species missing from the species catalog and a filter model that comes with media unlocking later than it (swapping it in would bring them early).
- **In the game:**
  - locked swaps, media and construction cards are greyed out and labelled "(locked)"; their tooltip starts with what is still missing ("Unlocks at reputation 30 (your best so far: 22) and with the goal A steady week."). The best so far is rounded down, so it never reads as the reputation needed;
  - the Species panel (the encyclopedia) lists every species in the tank's species catalog, locked or not, with filters for care level, temperament, swimming zone, size, "suits this tank" and "unlocked only". A species picked shows its care facts, its habitat and notes, what unlocks it, and how it would fare in the tank in view: its temperature and pH ranges against the water now, tankmates in both directions by the fish health rule (§5, step 1: harassment from the aggressor's temperament and relative size, Danger where it alone would pass the stress that harms, 0.5), its group against the fish of its kind already living there, and the water type;
  - the feedback line says what a step unlocked ("Unlocked: Harlequin rasbora, Compact heater, 300 W and Lava rock."), after the day's or a goal's message of the same step. Loading a game only notes what it has unlocked.

**The slice's unlocks** (all placeholders), measured in the same 28-day kept run as the objectives (`Aquaria.Scenario.SliceTankObjectives`):

| Content | Unlocks with | Unlocked in the kept run |
|---|---|---|
| Harlequin rasbora | reputation 30 | 24 h (day 2: the cycle's and school's rewards) |
| Hang-on-back filter | reputation 30 | 24 h |
| Compact heater, 300 W | reputation 30 | 24 h |
| Zeolite | reputation 30 | 24 h |
| Lava rock | reputation 30 | 24 h |
| Otocinclus catfish | reputation 35 and A cycled filter | 39 h (the second midnight) |
| High-output LED bar | A planted community | 72 h (day 4) |
| Amazon sword | A planted community | 72 h |
| Large automatic feeder | A week of good care | 183 h (the end of day 8) |
| Kribensis | reputation 50 and A steady week | 192 h (day 9) |

Everything the startup tank starts with, and the rest of the content, is offered from the start.

**Balancing note (M20).** The kept slice passes reputation 30 on its second day, when the first goals pay, so the reputation-30 offers open early: they give the first rewards something to show. The objective-gated offers follow the goals they name over the first nine days. A neglected tank's reputation falls toward its care (§7.10) and reaches them later or not at all. The rules are placeholders, to be tuned with purchasing (M21) and playtests.

### 7.14 Buying fish (M21, placeholder prices)
The Species panel sells fish for the tank in view. Each species has a price per fish (`PriceCoins`, content data in `Data/species.json`'s `price_coins`). A species' card, once picked, offers:
- **Buy one**;
- for a schooling species with fewer than its group in the tank, **Buy N for a group**, the number that completes it.

A purchase (`AAquariaTankActor::BuyFish`, from the HUD) is refused, saying why and changing nothing, when:
- the tank does not offer the species (its species catalog, or its stocking when it has none);
- the species is locked (§7.13);
- the tank has no room for that many (64 fish, living and dead);
- the funds do not cover Count × the price (§7.11's `Buy`).

Otherwise it is charged as one purchase ("Neon tetra x 6"), and the fish join the tank and its school at once, swimming in their species' zone. A rehomed fish keeps its place in the school, hidden, until the school restarts. When the school has no place left for a new fish, it is started again with every fish the tank holds.

**Stocking** is a rule of thumb for the player (`AquariaStocking`): the adult lengths of the tank's living fish against `StockingCapacityCmPerL` (0.67 cm per litre, about an inch per US gallon) × its volume.
- Up to 80% is comfortable, up to 100% crowded, and above that overstocked.
- It is guidance only. The simulation judges the tank by its water, which more fish load on their own.
- Each species' fit has a Stocking fact: the load now, and with one more of it.
- A buy button asks for confirmation when the species would not suit the tank or when the purchase would overstock it; its tooltip says which. The tooltip judges the species' own suitability (its water and tankmates) apart from the stocking, so an overstock alone is not reported twice. The species' badge and summary do count the stocking: in a tank that one more fish would overstock, every species reads "Unsuitable for this aquarium now", and "Suits this tank" lists none.

**Rehoming.** The fish panel's Rehome button, after a confirmation, takes a living fish out for good, with no coins back. Only a fish at 80% health or more can go (`FishRehomeMinHealth`); a sick fish's button is disabled and says to nurse it back first. Otherwise rehoming a dying fish would always pay: its death would not count against the day's care, and its body would not rot into ammonia. What it was about to excrete stays in the water as ammonia (§6).

The prices (placeholders):

| Species | Price | Its group | Adult length (the stocking it adds) |
|---|---|---|---|
| Neon tetra | 3 | 6 for 18 | 3.5 cm |
| Bronze corydoras | 5 | 6 for 30 | 6 cm |
| Pearl gourami | 12 | kept alone | 11 cm |
| Harlequin rasbora | 4 | 8 for 32 | 4.5 cm |
| Otocinclus catfish | 6 | 4 for 24 | 4 cm |
| Kribensis | 15 | 2 for 30 | 8.5 cm |

The slice tank's 226.8 L carry 152 cm by the rule. Its 12 neons, 6 corydoras and 2 gouramis (100 cm) fill 66%. A school of eight harlequins (36 cm) takes it to about 90%, crowded. Four otocinclus (16 cm) on top just pass 100%: overstocked.

**Balancing note (M21).** Fish are cheap next to equipment: a part costs 15–160 coins, and a well-kept tank earns 26–47 coins a day at first. The stocking is meant to be limited by the water, not by the coins. What overstocking costs is the water quality and, through it, the daily income (§7.10).

### 7.15 Installing and removing equipment (M22, placeholder prices)
The equipment panel installs and removes parts in the tank in view. A tank holds at most one part of each kind in the game, and always its one filter.

**Installing.** For a kind the tank has none of (heater, light, air pump, automatic feeder), the panel lists every model its equipment catalog offers, as "Install: {model} ({price})". The price is the one a swap to that model costs (§7.11).
- A button is disabled, its tooltip saying why, when:
  - the model is locked (§7.13);
  - the funds do not cover it;
  - it would not fit, by the same checks as a swap (§6): the heater against the glass and the other parts, the light's span, the air stone's room, the feeder's place on the rim.
- Its tooltip says what the part will do in this tank and how it comes set, from its model's content defaults:
  - a heater at its `DefaultSetpointC` (25 °C), switched on, with how close it would keep the water to that here;
  - a light on its timer from `DefaultOnHour` to `DefaultOffHour` (10:00 to 20:00);
  - an air pump in its model's `DefaultMode`. Both catalog pumps run while the lights are off: oxygen at night, and the CO2 left for the plants by day (in a tank with no light switched on, that is all the time, and the tooltip says so). Beside an air-driven filter, a new pump runs all the time instead, so the filter flows day and night (`AquariaEquipmentView::GetNewAirPumpMode`);
  - a feeder full and switched off, at its default times and portion, so it feeds only once the player has checked them and switched it on.
- `AAquariaTankActor::InstallEquipment` checks again, refusing with the reason: a tank that already has one of the kind, a model the catalog does not offer, a lock, the funds or the fit. A filter is never installed.
- An install is charged as one purchase, named after the model. The part goes in at once with a new id and is drawn; a heater or an air stone in the water is in the fish's way. The HUD says what came in, how it was set and what was paid.

**Removing.** The heater, light, air pump and feeder cards each have a remove button ("Remove the heater", and so on), which asks for a confirmation. Its tooltip says what the tank loses:
- without a heater, the water follows the room, between about its coolest and warmest, and the tooltip names the species that is too cold for (a tank whose temperature is held fixed keeps it);
- without a light, the tank is dark: algae stop growing, and plants slowly shrink, shedding leaves that rot into ammonia. A pump that runs while the lights are off then runs all the time;
- without an air pump, the surface trades gas only as the filter stirs it, or an air-driven filter stops;
- without a feeder, the fish are fed by hand, and the food in its hopper goes with it.

A removed part is gone, with nothing refunded, and the kind's install offers take its card's place. The filter is never removed: every tank keeps one, swapped for another model.

**Saves.** There is no new state. A tank saves the parts it has (version 15), so a removed part stays removed after a load, and an installed one keeps its id and settings.

The prices (placeholders, as for swaps):

| Kind | Models and prices |
|---|---|
| Heater | Compact 50 W 25, 100 W 30, 200 W 40, 300 W 50 |
| Light | Compact LED 30, Compact planted LED 70 (M32), Basic LED bar 40, Planted LED bar 90, High-output LED bar 160 |
| Air pump | Small 20, 150 L/h 35 |
| Automatic feeder | Automatic feeder 30, Large automatic feeder 50 |

**Balancing note (M22).** Removing earns nothing: there are no running costs to save (energy is metered, not billed, §8), and a part taken out costs its full price to put back. It is for a player who wants another setup, such as no air pump by day for a planted tank's CO2, or hand feeding.

### 7.16 Aquarium formats and buying aquariums (M23, placeholder prices)
The room holds its own aquarium, placed in the map, and up to three more the player buys (`AquariaRoom::MaxBoughtTanks`, a placeholder for the room's size). Every aquarium runs its own fixed-step simulation on the shared game clock and keeps its own water, filter, equipment, fish and day's tally. The coins, reputation, objectives and unlocks are the player's, shared by all of them.

**Formats are content.** `Data/tank_formats.json` (schema 1) defines each format the room sells. The import makes one data asset per format (`/Game/Aquaria/Data/Tanks/DA_Tank_*`) and a catalog (`DA_TankFormatCatalog`). A format has:
- a stable id (`tank.*`), a name, a description and care notes;
- its geometry: inside width, depth and height, water level, substrate, glass and stand;
- the filter it comes with (`StarterFilter`). Validation requires one, rated for at least the format's water and fitting its geometry: an aquarium never arrives without filtration, or with too little;
- its price and its unlock rule (§7.13).

`Data/tank_setup.json` (now schema 2) names the startup aquarium's format instead of spelling out its geometry, so its size is the format's. Its setup also carries the catalog the room sells. The startup format need not be unlocked.

| Format | Inside (cm) | Water | Filter it comes with | Price | Unlocks at |
|---|---|---|---|---|---|
| Nano 45 | 45 × 30 × 32 | 36 L | Compact internal (120 L) | 90 | the start |
| Cube 60 | 60 × 35 × 40 | 69 L | Compact internal (120 L) | 160 | reputation 25 |
| Classic 100 | 100 × 40 × 45 | 148 L | Compact canister (250 L) | 300 | reputation 35 |
| Classic 120 (the startup aquarium) | 120 × 45 × 50 | 227 L | Compact canister (250 L) | 420 | reputation 50 |

**Where they stand.** The room's own aquarium is place 0. Bought ones stand in places 1–3 along its width (`AquariaRoom::GetSlotTransform`): turned like it, their back glass in line with its back and their stands on the same floor. The places are the widest format's outer width plus 80 cm apart (`TankGapCm`; 202 cm with the catalog above), so any format fits any place. A purchase takes the lowest free place.

**Buying.** The Tanks panel lists the room's aquariums and the formats it sells. A format cannot be bought while it is locked, while every place is taken, or while the funds fall short (checked in that order; the panel says which). A bought aquarium (`UAquariaRoomSubsystem::MakeBoughtSetup`) has:
- its format's geometry and filter. The filter is new: its bacteria are unseeded, so the aquarium has to cycle before fish go in;
- the room aquarium's source water (its pH and KH), at the room's mean temperature;
- the room aquarium's catalogs, so the same species, items, media and equipment are offered;
- no heater, light, air pump or feeder, no fish and no aquascape. The player installs parts (§7.15), plants and stocks it.

Its state is built, then moved to the room's game time (`FAquariaTankSimulator::StartAt`): its clock, the install times of its parts and its day's tally start there. It is bought as one purchase named after the format, recorded against the new aquarium (`FAquariaSimulation::BuyTank`, which validates the state before charging). The camera turns to it, and the HUD says what comes next.

**Earning.** An aquarium earns its own day's pay, but only for the time it holds living fish (§7.10). A new aquarium cycling, empty, neither earns nor moves the reputation.

**Viewing.** One aquarium is in view at a time; the panels and actions are for it. Page Down and Page Up go to the next and previous aquarium in the room's order (its own first, then by place). The Tanks panel's View turns to one, and the tank chip names the one in view ("Cube 60 · 2 of 3"). Switching leaves construction mode, which works in one aquarium.

**Saves (version 16).** A save lists the bought aquariums (`bought_tanks`: id, format, place) beside every aquarium's state.
- A load first checks that this room can set them up: it has its own aquarium, sells every format named, and none has the id of an aquarium placed in the map. Otherwise nothing is loaded, and the reason is given.
- The load then takes away the aquariums bought after the save, their state with them; their cost is undone with the save's funds. It sets up those the save holds that are missing, which take their saved state.
- If the aquarium in view was taken away, the camera turns to the room's own.
- A version 15 save loads with no bought aquariums.

**Balancing note (M23).** The prices are placeholders. Daily pay is flat per aquarium (60 coins at full care, §7.10) and does not grow with size, so a small aquarium is the cheapest way to more income. A Nano 45 with a heater and a compact light costs about 145 coins before fish, and pays it back in a few well-kept days. A light bar must not be longer than the tank is wide (§7.15's 90 to 110 cm bars suit only the Classic formats), so M32 added two short lights, 40 and 55 cm, for the Nano 45 and the Cube 60: the M32 soak found that neither could take a light. `Aquaria.Content.ImportedTankFormatsMatchJson` checks that every format can take a heater and a light rated for its water that fit it. Larger formats offer room for more and bigger fish, and steadier water, but no more pay. Scaling pay with stocking or volume is left for playtests.

### 7.17 Cycling a new aquarium (M33, placeholder targets)
A bought aquarium comes with a new filter whose bacteria are unseeded (§7.16). Fish should wait until the filter has cycled: until its bacteria convert the waste fast enough that ammonia and nitrite stay low.

**The bacteria grow to the waste they get.** §5's growth law has each group grow on its substrate and starve without it. At a steady load, a population settles at about 26 times (ammonia converters) and 19 times (nitrite converters) the nitrogen it receives a day, whatever its media could hold. So a canister on a light load cycles with most of its media unused: its maturity, the share of the media colonised, stays low. Maturity alone cannot say whether a tank is cycled. Until M33 the panels called a filter established at half maturity, which a Classic aquarium's canister never reached empty (the M32 soak).

**What counts as cycled** (`AquariaCycling::Assess`, `FAquariaCycleStatus`, read only):
- Each group could convert `CycledBacteriaMgNPerDay` (20 mg N a day, *placeholder*) at full rate: capacity × maturity summed over every filter's media. When `CycledMaturity` (half) of the media's capacity is less, that share is enough instead, so a small filter is not asked for more than it can hold.
- With fish in, what would take their waste at the nitrite Caution reading is enough when it is less still: their waste over 0.337 (below), about three times it. Bacteria settle to the waste they get, so a tank stocked lightly keeps fewer than 20 and must not be sent back to cycling.
- Ammonia and nitrite read Safe.

Nothing is remembered: a tank is judged as it is each time. One whose readings rise is catching up; one whose bacteria starve below its need, as an empty tank no longer fed does, is cycling again.

The stages are:
- *no media*: no filter, or none with media for bacteria;
- *ammonia*: the ammonia converters are short;
- *nitrite*: the ammonia converters have grown and the nitrite converters are short;
- *catching up*: both have grown, but ammonia or nitrite reads Caution or worse;
- *cycled*.

How far it has come is the weaker group against the target.

**What the bacteria take.** `ComfortableWasteMgNPerDay` is the fish waste each group would convert with ammonia or nitrite at its Caution reading, at the water's temperature, pH and oxygen, in filters with water flowing through them. At the Caution readings, ammonia is 0.578 of the bacteria's full rate and nitrite 0.337, so 20 mg N a day of each group takes about 6.3 mg N a day of waste. A fish makes about 1.03 mg N a gram a day at its full ration (`GetFishWasteMgNPerDay`: what it eats less what it keeps, plus basal excretion), so the target takes about 6 g of fish. The room for more fish is what the bacteria take beyond the fish's waste now, over one fish's waste, rounded down (`GetRoomForFish`). More waste than that raises a reading to Caution while the bacteria grow to it; they double in about a week at most.

**How to cycle an empty aquarium.** Feed it about `CyclingFoodMgPerDay` (60 mg a day, *placeholder*), by hand or with an automatic feeder, as if it held fish. The food rots to ammonia, which the bacteria live on; nothing else feeds them in an empty tank. Measured (`Aquaria.Sim.Cycling.EmptyTankCycles`) at 25 °C with 60 mg a day in four portions and no water changes:

| Format | Cycled on day | Bacteria then (ammonia / nitrite converters, mg N a day) | KH then | Peak ammonia / nitrite (mg/L as NH3 / NO2) |
|---|---|---|---|---|
| Nano 45 | 37.5 | 23.0 / 20.0 | 1.26 dKH | 0.86 / 5.24 |
| Cube 60 | 42.2 | 24.4 / 21.5 | 1.56 dKH | 0.60 / 3.49 |
| Classic 100 | 24.8 | 32.1 / 23.8 (7% and 5% of its media) | 1.90 dKH | 0.15 / 0.70 |
| Classic 120 | 29.1 | 36.4 / 26.2 | 1.92 dKH | 0.13 / 0.59 |

- Every format cycles within the 45 days the test promises, and stays cycled two weeks later, fed the same. The Nano's KH is then 0.93 dKH (pH 7.41): the water panel advises buffer.
- Unheated, at the room's 21 °C, the Classic 100 cycles on day 31.8.
- Unfed, a tank stays at the ammonia stage: after 30 days nothing has grown.
- Less food is slower: on 40 mg a day the Nano takes 68 days and the Cube 65.5. On 30 mg the sponge formats never reach the target.

**Stocking a cycled aquarium** (`Aquaria.Sim.Cycling.StockingWithinWhatTheBacteriaTake`, the Classic 100 just cycled):
- 5 fish of 1 g, 90% of what its bacteria take, never raise ammonia or nitrite to Caution (peaks 0.047 and 0.142 mg/L).
- Three times as many (18) spend 11.3 days at Caution or worse (peaks 0.206 and 0.727 mg/L) while the bacteria grow to 126 and 101 mg N a day.

**What the player sees.**
- *Tanks panel*: each aquarium's entry says how far it has cycled and what to do. Empty, it says to feed it about 60 mg a day; with fish, it says to watch ammonia and nitrite and feed lightly. It says nothing once a stocked aquarium has cycled. A filter that is not running is named instead, whatever the stage: its bacteria convert nothing.
- *Filtration panel*: the card's status ("bacteria still establishing (the tank is 54% of the way to cycled)", or catching up) and its maintenance (leave the media alone). An effects line says how far the tank is against the target, or, once cycled, what the bacteria convert, what the fish make, and what the media could hold.
- *Water panel*: the ammonia and nitrite causes name a group still establishing (how far) or grown but catching up. In an empty aquarium whose filter runs with media for bacteria, their action is to wait: no fish to harm, and a water change would take the bacteria's food. Low KH while it cycles calls for buffer rather than a water change. With no filter running, the usual actions stand: the ammonia would never fall.
- *Species panel*: a Filter bacteria fact says whether the bacteria are ready and about how many more of that species they take. A purchase asks first, saying why, when they are not ready or would get more waste than they take now. This covers no media, a filter that is not running, a tank still cycling or catching up, or more fish than the room. In an empty tank, a fish whose waste alone is more than the bacteria take is advised against: start with smaller fish, or feed the tank more for a while (waiting would not grow them).
- *Equipment panel*: a feeder in an empty aquarium says its food grows the bacteria, and how much is enough.
- *HUD*: with the goal messages on, the feedback line says once when an aquarium goes from cycling to cycled, in view or not. A tank cycling usually passes through catching up first (its nitrite converters grown while nitrite still reads high, as in three of the four formats above), and stays noted as cycling then (`AquariaRoomView::NotedStage`). A load says nothing of the stages it brings. Like the other reports, a notice that comes while a problem is on screen is dropped; the Tanks panel keeps the stage.

**Simplifications.**
- The comfortable waste leaves out the plants' ammonia uptake.
- A fish fed less makes less waste than the full ration counted.
- Nothing seeds a new filter from an old one except moving the media with a filter swap (§6).
- The targets and the advised food are placeholders for playtests.
- The objective "A cycled filter" (§7.12) still counts the bacteria's share of the media (80%). The startup aquarium's established filter meets it, and a bought aquarium's cycle does not count toward it.

## 8. Simplifications (intentional, gameplay-first)
- The tank is well mixed, and there is no settling of particulates onto the substrate. Shed plant leaves are the exception: they settle as litter, which is not drawn, not cleanable yet (substrate vacuuming arrives with maintenance) and not removed by water changes.
- Food is eaten instantly when offered: the simulation decides at the moment of feeding which fish eat how much. The visible pellets and the fish chasing them (M2) only show that outcome and never change the simulation.
- Fish physiology uses shared tuning values. Species data supplies each fish's body mass, which scales its ration, waste and respiration.
- Heat (M12) is one well-mixed water temperature losing heat to the room through a single heat-loss figure (W/K). There are no layers or hot spots near the heater, no lid or cover choice, no evaporation loss of water (evaporation is folded into the surface's heat loss), and the glass, substrate and decorations store no heat. The room follows a fixed daily cosine: no seasons, weather or heating schedule. A heater has no warm-up or lag, all its power heats the water, and its thermostat reads the water exactly. Half of a running pump's power heats the water (`PumpHeatToWaterFraction`, a *placeholder*). Nothing can cool the water: a room warmer than the setpoint warms it (the panel says so). The equipment panel's daily figures assume the water stays at the setpoint (a quasi-steady estimate, sampled every 15 minutes). A heater too weak to hold the setpoint with the room at its mean counts as running all day. One that holds it at the mean but not at night is credited only for the hours it is short, not for warming the water back up afterwards, so in a room with a wide daily swing it runs more than the panel says. Water changes add water at the tank's own temperature. There is no ice or boiling: the water stays within 0–50 °C.
- The pH (M10) comes from carbonate chemistry alone: alkalinity is all carbonate, hydroxide and protons (no phosphate, borate or humic acids, so driftwood, peat and leaves do not soften or acidify the water), activities equal concentrations (no ionic strength), and there is no general hardness (calcium and magnesium), no mineral dissolution from substrate or rocks, and no sodium from buffer. CO2 is the only gas besides oxygen, every respiration and photosynthesis trades one CO2 per O2 (`RespiratoryQuotient` 1), and the room's CO2 and the source water's KH and pH are fixed. Algae are not limited by CO2. There is no CO2 injection yet (Phase 4 equipment). Fish are not harmed by CO2 itself: the levels a tank without injection reaches (a few mg/L) are harmless, and the panel shows CO2 only in the pH's explanation.
- Fish health (M9) is one health value and one stress value per fish, driven by the stressors of §5 step 1. There are no diseases, parasites or injuries, no growth or ageing, no breeding, no species-specific sensitivity (every species shares the stress thresholds; species differ by their tolerated ranges, group size, size and temperament) and no acclimatization. Stressors combine as independent probabilities. Harassment depends only on aggression and adult length, not on numbers, hiding places or territory. Nitrate harms slowly and late. Resilience only slows health loss, not recovery. A fish that dies sinks straight down in the view and rests on the bottom or on whatever it lands on, plants included.
- Nitrogen leaves the tank only through water changes, cleaning, retention in fish tissue, and trimmed or removed plants. There's no denitrification.
- Plants (M7) are limited by light, temperature, nitrogen, CO2 (M10) and room only: no bicarbonate use, phosphate, iron or other nutrients, no plant death or melting, and no propagation or runners. Every plant is lit equally (no shading, no depth, no spectrum), and the light switches fully on and off on its timer (no sunrise ramp). A plant item's obstacles, picking and construction checks use its placed size, not its grown size; it is drawn taller or shorter (√fullness, quantized to 2%, between 30% and 125% and below the water surface). Undoing the removal of a plant replants it young, at `NewPlantFullness`, not at the size it had. A plant's full size scales with the square of its item's scale.
- Dissolved organics (M11) are one pool with one tint, standing for humic substances and tannins.
  - They have no acid-base chemistry: driftwood does not soften or acidify the water (see the pH bullet above).
  - They hold no nitrogen, and breaking them down uses no oxygen.
  - They do not harm fish.
  - Tannins leach at a fixed share per day of what is left. Soaking new driftwood before it goes in is the setup's `InitialTanninFraction`: the slice's wood starts with 5% of a new branch's tannins.
  - Activated carbon takes only dissolved organics, not medications or other compounds, and cannot be regenerated.
  - Zeolite takes only ammonia, never releases it again (real zeolite can, in salty water) and exchanges no other ions.
  - The content's chemical media hold no debris and no bacteria: they have no capacity for either, though the model would allow a medium that does.
- Lights and air pumps (M13): a light is one number, its intensity, with no spectrum, colour or heat into the water (its heat goes to the room), and it switches fully on and off on its timer. Several lights add up, clamped to 3. Light reaches every plant equally. An air pump only speeds the surface's gas exchange (`AirReaerationPerAirTurnover`): the bubbles carry no oxygen of their own into the model, it adds no current the fish feel and no noise, and its stone never clogs. It decides whether to run from the light level at the start of each step. An air pump wears (M16, below); a light does not. The tank draws the light as a bar with a rect light under it (300 cd per light level, a *placeholder*) and the air pump as a stone, an airline and a body on the shelf, with bubbles while it runs; none of this is verified on screen (rendering needs a GPU machine).
- Automatic feeders (M15): a feeder runs on batteries that never run out (no power or energy meter), drops exactly its portion at its hour (no clumping, drift of the clock or humidity; its drum jams only when worn out, M16), and its food never spoils in the hopper. A refill is paid for (M18). Every feeding falls at the start of its step, up to a step early (a minute at the game's step), and the fish eat at once, as with hand feeding. The drum is drawn on the back rim, left of the middle, out of the water; its food falls at a point on the surface under the drum's opening. Only the tank's first feeder is drawn and swappable in the game; the simulation runs any number.
- Filter types (M14): a type differs by its values (flow, power, media, how much its return stirs the surface, whether air drives it) and its placement, not by its hydraulics. There is no flow path through the media, no bypass when clogged, no splash or noise and no water level in a hang-on-back's box. A sponge filter's flow is linear in the air it gets, up to its maximum, with no lift height or tube size; several air-driven filters share the air equally (one gang valve), and an air pump driving a filter still counts its full air for the surface exchange. Swapping a filter moves its bacteria to the new media at once and evenly; real biofilm moves only with the media that carry it. Only the tank's first filter is drawn and swappable in the game; the simulation runs any number. Adding a second filter is not offered yet (Phase 5, with purchasing).
- Equipment wear (M16): each part has one condition that falls linearly with its use (hours running or switched on, or feedings) at a rate set by its model's life; only a filter's pump wears faster, while its media are clogged. There are no random faults, no failure before the life is used up, and no wear from heat, hard water, power cuts or switching. A failed filter pump or air pump still draws its power (a stalled motor). A heater fails off, never stuck on, so it cannot overheat the tank. Media do not wear: their state is their debris, bacteria and load (§5 step 4). Lights and the feeder's batteries do not wear. A service makes the part as new, at its model's service price (M18). A condition that is not a number counts as new everywhere (not failed, full flow) and is corrected to 1 at the step's end.
- The economy (M17) has one currency (coins) and one reputation:
  - Income is a reward for the care a tank gets (§7.10). It does not depend on the fish's number or rarity or on the aquascape.
  - There are no running costs: the energy each part uses is metered but not billed.
  - Each tank's day is tallied and paid on its own clock. Tanks whose days end in different steps are paid at the reputation each finds.
  - A step is scored once, at its end: a band crossed and recrossed within one step (a minute at the game's step) is not seen.
  - Objectives (M19) are fixed, one-off and shared by every tank: no daily or repeatable goals, no chains other than `Requires`, and no failing an objective. A held condition is checked at each step's end, so a break shorter than a step is not seen; a held objective's streak restarts after any break, however short. SchoolKept counts the tank's best schooling species, not each species. ClearedClog watches one filter at a time: the most loaded one when it clogs. Swapping that filter for another model also counts as cleaning it, since a swap carries the bacteria over evenly and fits clean media (the filter types' simplification above). A reward's reputation is added once and then drifts with the rest. The objectives' words are content text; the panel's own texts are English until localization.
  - Unlocks (M20) are one-way and shared by every tank: what is unlocked stays unlocked, since the highest reputation never falls and objectives stay complete. Nothing unlocks with coins or time alone, and nothing is hidden: locked content is listed with what unlocks it. An old save (version 14) kept only the reputation it was saved with, so content a reputation since lost had unlocked is locked again after loading it. The unlock announcement names at most three offers, counts the rest, and looks at the tank in view's catalogs; like the other messages, a more pressing one in the same step replaces it (the panels still show what is unlocked). The encyclopedia judges a species against the water and fish there now, not the load it would add or how the water would move, and every aquarium holds fresh water. It has filters but no text search. The rules are content text and placeholders; the panel's own texts are English until localization.
  - Spending (M18): prices are fixed, with no sales or discounts, and a swapped-out part is not sold back. A part whose model is not in the content (an old save's) is serviced free, and a medium the catalog does not know is replaced free from its saved values. A refill is rounded up to whole coins, and a dose of buffer costs its full price even when the KH limit lets it add less (at the limit it is refused before any price). There is no debt or loan: what costs more than the funds is refused. Transaction labels are stored as English text until localization.
  - Buying fish (M21):
    - Fish arrive at once, adult, healthy, half hungry and at their species' adult mass: no shipping, acclimation, quarantine or disease.
    - They are bought only for the tank in view, as many as it has room for.
    - A rehomed fish earns nothing, and only a healthy one (80% or more) can go.
    - Stocking is a length-per-litre rule of thumb, guidance only. It ignores body shape, filtration, plants and swimming zones, and nothing in the simulation reads it.
  - Installing and removing equipment (M22):
    - A tank in the game holds one part of each kind, and always its one filter. The simulation would take more, but the layouts draw only the first of a kind.
    - A part goes in at once, with no wiring, placing or setup. It comes set to its model's defaults, which the player then changes on its card.
    - A removed part is gone with nothing refunded. There is no inventory: it cannot be kept, sold or moved to another tank. A feeder's hopper food goes with it.
  - Buying aquariums (M23):
    - An aquarium arrives at once, on its stand, filled and its filter running. Nothing is carried, filled or levelled.
    - The room has three fixed places beside its own aquarium. They cannot be chosen, and nothing else stands in the room.
    - A bought aquarium cannot be sold, moved or emptied, and the room's own cannot be replaced.
    - Every aquarium is filled with the same source water and stands in the same room, at the same temperature.
    - Pay is flat per aquarium and does not grow with its size or stocking (§7.16).
    - Only the aquarium in view is acted on and drawn up close. The others run, and their drawing is unverified on screen (rendering needs a GPU machine).
- Decomposition doesn't depend on oxygen.
- Algae (M8) are two pools, a film and floating algae, with no species (no hair algae, diatoms or cyanobacteria). They depend on light, nitrogen and plant competition only: no temperature effect, no phosphate, no CO2. Film capacity scales with the water's volume, not the glass area. There is no UV clarifier, blackout or algae-eating fish yet (UV arrives with more equipment in Phase 4). Since M13 the light's timer is a player lever: algae grow only while the light is on. The film is drawn as a green tint on the side glass and back panel, and floating algae as a green water surface (quantized to 2%). The blockout tank has no front pane, so the view into the tank is never tinted. This is unverified on screen: rendering needs a GPU machine.

### 8.1 Water-quality bands (M3, gameplay thresholds)
The water panel rates each reading Safe ("Good"), Caution or Danger. The thresholds live in one place, `FAquariaWaterGuidance` (held by `FAquariaSimulation::Guidance` and validated when the subsystem starts). They are simplified gameplay values, loosely based on common freshwater husbandry guidance, not veterinary limits. The bands are presentation: fish health (M9) uses its own tuning thresholds (§5 step 1), chosen so that stress starts where Caution starts (0.25 mg/L of ammonia or nitrite, 40 mg/L of nitrate, oxygen below 5 mg/L, temperature or pH outside the range). Ammonia stress is judged on effective ammonia (scaled by pH and temperature): the water panel's ammonia help says so, and the fish panel's ammonia stress reading gives the factor when it is far from 1.

| Reading (test-kit units) | Caution from | Danger from |
|---|---|---|
| Total ammonia, mg/L as NH3 | 0.25 | 1.0 |
| Nitrite, mg/L as NO2 | 0.25 | 1.0 |
| Nitrate, mg/L as NO3 | 40 | 80 |
| Dissolved oxygen, mg/L | below 5 | below 3 |
| Temperature | outside the tolerated range | more than 2 °C outside it |
| pH | outside the tolerated range | more than 0.5 outside it |
| KH (M10), dKH | below 0.5 | below 0.25 |

- The simulation stores nitrogen masses; the panel converts them to the units a test kit shows (`GetAmmoniaMgPerL` and its siblings).
- **KH** (M10) harms no fish itself, but it is the buffer against a pH crash, so it counts toward the overall band: Caution means little buffer is left and the pH can start to fall, Danger that it can crash within days. The thresholds are set for the soft-water slice (it starts at 1 dKH and the kept routine holds it at 0.7–1.05). The pH reading's explanation gives the current free CO2 and says the pH follows the KH and the CO2; its action depends on the cause:
  - acid water with low KH asks for a water change and buffer;
  - acid water whose CO2 is trapped asks for the flow back: get a stopped filter running, or rinse a clogged one (below half its flow); with no filter at all, for buffer;
  - acid water with plenty of KH and a running filter asks for buffer or softer-water species;
  - alkaline water with KH more than 0.25 dKH above the source water's (buffer added) asks for no more buffer and for water changes, which bring it back down;
  - alkaline water with less KH than that would only get more KH from a water change, so the action names the cause instead: plants taking up CO2 in the light (it falls back at night), or the source water's KH; either way, species that suit the pH.

  Water changes and buffer report the new KH and pH; every KH the player sees reads as a test kit would (`FAquariaWaterGuidance::GetTestKitKhDkh`: a slightly negative alkalinity reads 0).
- Temperature and pH are rated against every species in the tank, and the least tolerant species decides. An empty tank uses a general tropical range: 22–28 °C and pH 6.5–8.0.
- **Clarity is appearance, not chemistry.** It is particle clarity × algae clarity ÷ 100 × the tint's transmission, where:
  - particle clarity = 100·e^(−suspended solids per L ÷ `ClaritySolidsScaleMgPerL`);
  - algae clarity = 100·e^(−floating algae per L ÷ `ClarityAlgaeScaleMgPerL` (4 mg/L)) (M8);
  - the tint's transmission = e^(−dissolved organics per L ÷ `TintScaleMgPerL` (25 mg/L)) (M11).

  The water panel names the cause:
  - green with floating algae, cloudy with particles, or tinted yellow-brown, when that cause alone is below the hazy threshold;
  - otherwise, every cause that dims the water noticeably (below 98%).

  For the tint, the panel says what to do, naming media from the tank's catalog:
  - replace the used-up medium;
  - get a stopped filter running (its media take up nothing without flow);
  - put the tank's medium for the tint in the chemical slot. If the slot holds zeolite, swap it once the ammonia is under control;
  - with no chemical slot, or no such medium offered, let water changes lighten it.

  The ammonia reading suggests the tank's ammonia medium for a young filter only while the chemical slot has none, and never claims a stopped filter's media take anything up.

  A tint dims the plants' light, and the plants panel says so. The algae panel uses the same rule (green water from algae clarity below the threshold); its other thresholds (film coverage 5%, 25% and 60%, a green tint below 97% algae clarity, growth slow below 0.05 and fast from 0.15 a day) are presentation constants in `AquariaAlgaeView.h`. It is Caution ("hazy") below 85% and never Danger, and it is left out of the overall water band: clear water can still be toxic, and cloudy water need not be.
- A reading that is not a number is Unknown. The overall band is the worst reading; it is Unknown only if some reading is unknown and every other one is Safe.
- Trends compare the newest sample with one at least 2 game hours older (nitrate: 12 hours; KH: 20 hours with a 0.01 dKH tolerance, so the few hundredths a kept tank loses a day show and the light hours' nitrate uptake does not hide them), within a small tolerance per reading. The panel records a sample every 10 game minutes and keeps the last 24 hours. The history is presentation only and is not saved.

## 9. Deferred, and where it lands
- Chemical media: done in M11 (activated carbon and zeolite, saturation, exhaustion warnings, replacement, swapping media of the same process), with the limits listed in §8.
- Plants: done in M7 (growth, light schedule, nitrogen uptake including nitrate, oxygen, shedding, trimming), with the limits listed in §8. Algae: done in M8 (film and floating algae, plant competition, scrubbing, green water), with the limits listed in §8. Fish health and stress: done in M9, with the limits listed in §8. Alkalinity, CO2 and pH: done in M10 (the KH buffer used up by nitrification, CO2 from respiration, plants and the air, pH solved from both, buffer dosing), with the limits listed in §8. CO2 injection, general hardness and water conditioners: Phase 4 equipment and content.
- Heater and room temperature: done in M12 (thermostat, room cycle, pump heat, setpoint, switch and swaps, the equipment panel), with the limits listed in §8. Installing a heater in a tank without one: done in M22. Several heaters per tank in the game, and cooling: later equipment content. Lights and air pumps: done in M13 (timers, switch, modes, swaps, energy, the equipment panel and advice), with the limits listed in §8. Filter types: done in M14 (canister, internal, hang-on-back and air-driven sponge filters, surface agitation, swapping a filter with its bacteria), with the limits listed in §8. An automatic feeder: done in M15 (feeding times, portion, hopper, switch, swaps, the equipment panel and advice), with the limits listed in §8. Equipment wear: done in M16 (filter pumps, heaters, air pumps and feeder drums wear with use and fail, services, the panels' condition rows and warnings), with the limits listed in §8. Services and replacements are paid for since M18. Random faults may follow if playtests want surprises.
- Economy: the coins, reputation, daily income from care and the finance panel are done in M17, and prices and spending in M18, with the limits listed in §8. The rest of Phase 5:
  - M19: objectives, done (§7.12), with the limits listed in §8;
  - M20: unlocks and the species encyclopedia, done (§7.13), with the limits listed in §8;
  - M21: buying and rehoming fish, done (§7.14), with the limits listed in §8;
  - M22: installing and removing equipment, done (§7.15), with the limits listed in §8;
  - M23: aquarium formats and buying aquariums, done (§7.16), with the limits listed in §8. This completes Phase 5's planned milestones; more species, plants, equipment and formats can be added as data. Phase 6 (UI polish and accessibility, audio, visual effects, camera presets, profiling) and Phase 7 (settings, packaging, release checks) follow (`ROADMAP_AND_ACCEPTANCE.md`).
  - M24 (Phase 6): the player's settings and accessibility, done. They change the presentation only (`TECHNICAL_ARCHITECTURE.md` §11, *Settings and accessibility*); the simulation and saves are unchanged.
  - M25 (Phase 6): camera views, drift and keyboard navigation of the HUD, done. Presentation only (`TECHNICAL_ARCHITECTURE.md` §11, *Camera views and keyboard navigation*); the simulation and saves are unchanged. Audio, visual effects and profiling follow.
  - M26 (Phase 6): sound, done. Presentation only (`TECHNICAL_ARCHITECTURE.md` §11, *Sound*): the sounds follow the state (`AquariaTankSounds::ComputeLevels`) and change nothing in it; saves are unchanged. The settings file is version 2. Visual effects and profiling follow.
  - M27 (Phase 6): water effects, done. Presentation only (`TECHNICAL_ARCHITECTURE.md` §11, *Water effects*): the specks follow the particle clarity, the bubbles the running air pumps, the ripples the light and the clarity (`AquariaWaterEffects::ComputeEffects`); they change nothing in the state, and saves are unchanged. Profiling follows.
  - M28 (Phase 6): profiling and graphics settings, done. Presentation only (`TECHNICAL_ARCHITECTURE.md` §11, *Graphics settings and profiling*): the simulation and saves are unchanged; the settings file is version 3. Measured on this machine, the frame is limited by its integrated graphics chip, not by the simulation or the game thread. Phase 7 (packaging and release checks) follows.
  - M29 (Phase 7): packaging and Windows build verification, done (`TECHNICAL_ARCHITECTURE.md` §11, *Packaging*). The simulation is unchanged. Measured in a packaged game with four aquariums, the game thread takes 1.6 ms a frame paused and 2.2 ms at the fastest speed: the simulation costs about 0.6 ms.
  - M30 (Phase 7): save compatibility, done. Golden files: a real save of every version from 1 to 16 and a real settings file of every version, each written by the last build of its version, load through today's migrations with every value they held unchanged (`TECHNICAL_ARCHITECTURE.md` §11, *Save and load*, *Golden files*).
  - M31 (Phase 7): window mode and resolution settings, done (`TECHNICAL_ARCHITECTURE.md` §11, *Display settings*). The simulation and saves are unchanged; the settings file is version 4.
  - M33 (Phase 7): cycling a bought aquarium, done (§7.17). The simulation and saves are unchanged: `AquariaCycling` judges the state the bacteria already have, and the panels, the HUD and the soak's keeper read it.
- Diseases, breeding, growth and ageing of fish: not planned before Phase 5's content work.
- Save/load: done in M4 for all the state above (`TECHNICAL_ARCHITECTURE.md` §11, *Save and load*). Each system added later saves its own state and raises the save version with a migration.

## 10. Test coverage (Filtration spec §12)
| Spec test | Automation test |
|---|---|
| 1 Installation assigns tank | `Aquaria.Sim.Filter.InstallAssignsTank` |
| 2 Flow when powered | `Aquaria.Sim.Filter.FlowRequiresPower` |
| 3 Clogging reduces flow | `Aquaria.Sim.Filter.CloggingReducesFlow` |
| 4–5 Mechanical captures solids, media gain debris | `Aquaria.Sim.Filter.MechanicalCapturesSolids` |
| 6 Maturation increases capacity | `Aquaria.Sim.Bio.MaturationIncreasesCapacity` |
| 7 Ammonia → nitrite | `Aquaria.Sim.Bio.AmmoniaConvertsToNitrite` |
| 8 Nitrite → nitrate | `Aquaria.Sim.Bio.NitriteConvertsToNitrate` |
| 9 Bio does not remove nitrate | `Aquaria.Sim.Bio.DoesNotRemoveNitrate` |
| 10 Chemical media remove only their target | `Aquaria.Sim.ChemicalMedia.TakesOnlyItsTarget` |
| 11 Chemical media lose effectiveness when saturated | `Aquaria.Sim.ChemicalMedia.FillsUpAndIsReplaced` |
| 12 Pump failure | `Aquaria.Sim.Filter.PumpFailureStopsFlow` |
| 13 Cleaning restores mechanical capacity | `Aquaria.Sim.Filter.CleaningRestoresMechanicalCapacity` |
| 14 Aggressive cleaning harms bacteria | `Aquaria.Sim.Bio.AggressiveCleaningReducesBacteria` |
| 15 Water changes dilute | `Aquaria.Sim.Water.WaterChangeDilutes` |
| 16 Save/load | `Aquaria.Save.Codec.RoundTripIsExact`, `Aquaria.Save.Codec.RejectsBadFiles`, `Aquaria.Save.Migration`, `Aquaria.Save.Storage`, `Aquaria.Sim.Save.StateValidation`, `Aquaria.World.SaveAndLoad` |

Additional tests:
- Frame-rate independence and bounded catch-up.
- Mechanical filtration does not change dissolved ammonia.
- No flow means no nitrification.
- Oxygen recovers faster with filter flow.
- Feeding changes hunger and waste.
- Unit conversions and tuning validation.
- Whole-system scenarios: nitrogen mass balance (with plants planted, grown, trimmed, resized and removed, and fish dying, rotting away and taken out), validity under stress (including 1-hour steps and 40 fast plants), and the new-tank cycle.
- Plants (M7), `Aquaria.Sim.Plants.*`: the light schedule; growth needs light, nitrogen and warmth; uptake prefers ammonia and never takes more than the water holds; oxygen by day and night; overgrowth, shedding, litter and trimming; aquascape edits keep plants in step; validation. In the game: `Aquaria.UI.Panels.PlantView` (the plants panel's content), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (its widget and trim actions) and `Aquaria.World.Plants` (planting, drawing growth, trimming through the HUD, undo, and loading a version 2 save).
- Fish health (M9), `Aquaria.Sim.FishHealth.*`: ammonia toxicity against pH and temperature; each stressor and their combination; stress rising and falling, harm, recovery and resilience; the cause of death when a fish dies after its water is fixed; death, rotting and removal with the nitrogen balanced; the species table and its validation. `Aquaria.Sim.Scenario.NewTankSyndrome` and `Aquaria.Sim.Scenario.Starvation` give the figures in §7.2, and the slice scenarios assert that a kept tank harms no fish. In the game: `Aquaria.UI.Panels.FishView` (the fish panel's condition, causes, compatibility, dead fish and summary), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the fish chip, dead-fish advice and its Remove action), `Aquaria.Fish.School.DeadFishSinkRollAndStayContained`, `Aquaria.Fish.School.DeadFishLoadedAtRestAreContained`, `Aquaria.Fish.School.WeakFishSwimSlower` and `Aquaria.Fish.BodyPlan.RestingHalfHeightBoundsTheDrawnFish` (dead and weak fish in the view), `Aquaria.World.FishDeathAndRemoval` (the species table from content, a death shown and announced, removal through the HUD, and a save with a dead fish) and `Aquaria.Save.*` (version 5 saves health, stress, dead fish and the species table; older saves load with healthy fish).
- pH, KH and CO2 (M10), `Aquaria.Sim.Carbonate.*`: the equilibrium constants and solver against reference values; the protons and carbon balancing over ten days with and without algae (the alkalinity matching the nitrogen cycle's protons in both, the algae's ammonium and nitrate uptake reported apart); the direction of every process (nitrification, excretion, plant uptake of ammonium and nitrate, respiration in sealed water); surface exchange toward the air with and without flow; the day-night swing; water changes and buffer (including the limit); nitrification stopping in acid water and tuning validation (including a source water too hard for its pH). `Aquaria.Sim.Scenario.OldTankSyndrome`, `Aquaria.Scenario.SliceTankNoWaterChanges` and `Aquaria.Scenario.SliceTankThirtyDays` give the figures in §7.3. `Aquaria.Sim.Guidance.*` covers the KH bands and `Aquaria.Sim.Save.StateValidation` the alkalinity and carbon checks. In the game: `Aquaria.UI.Panels.WaterView` (the KH reading, the pH's explanation and cause-dependent actions, KH shown as 0 when negative, its history), `Aquaria.UI.Panels.PlantView` (a plant held back by CO2 says so in its growth detail but needs no care), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the Add buffer button), `Aquaria.World.HudPanelsAndPicking` (buffer and water changes through the HUD report KH and pH), `Aquaria.Content.*` (the setup's KH) and `Aquaria.Save.*` (version 6 saves alkalinity and carbon; version 5 saves load at 1 dKH, keeping their pH).
- Filter media and dissolved organics (M11):
  - Simulation:
    - `Aquaria.Sim.ChemicalMedia.*` covers carbon taking only organics and zeolite only ammonia, filling up, losing effect and being replaced, and zeolite's nitrogen and protons.
    - `Aquaria.Sim.Organics.*` covers decay, tannins, breakdown and water changes, and resized or replaced items keeping their tannins.
    - `Aquaria.Sim.Filtration.MediaCaptureEfficiency` covers floss against the sponge.
    - `Aquaria.Sim.Scenario.ZeoliteInANewTank` and `Aquaria.Scenario.SliceTankTannins` give the figures in §7.4.
  - In the game:
    - `Aquaria.UI.Panels.FilterView` covers media use, swaps and maintenance advice.
    - `Aquaria.UI.Panels.WaterViewTintAndZeolite` covers the tint as the clarity's cause, with the action for each state of the carbon, and the ammonia explanation's zeolite hints.
    - `Aquaria.UI.Panels.PlantView` covers the tint as what holds a plant back.
    - `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` covers the swap buttons and their confirmation.
    - `Aquaria.World.HudPanelsAndPicking` covers swaps through the HUD and refused swaps.
    - `Aquaria.World.Plants` covers the drawn tint.
    - `Aquaria.World.Aquascape` covers new driftwood getting all its tannins, and a resized item keeping what it has left.
  - Content:
    - `Aquaria.Content.*` covers media assets and the catalog matching `Data/filter_media.json`, media, tannin and setup validation, and the setup's starting tannins.
  - Saves:
    - `Aquaria.Save.*`: version 7 saves organics, media and tannins; version 6 saves load with clear water, media as they were, and no tannins.
- Heat (M12):
  - Simulation: `Aquaria.Sim.Heat.WaterFollowsTheRoom` (the exact solution against small steps, the time constant, pump heat, the room's daily cycle, heat balancing, fixed temperature without a heat loss), `Aquaria.Sim.Heat.ThermostatHoldsTheSetpoint` (the switching band, duty, energy against the loss, switching off and on, a weak heater, a warm room, two heaters), `Aquaria.Sim.Heat.HeaterActions` (setpoint, switch, swap, validation, the heat loss of a tank's size) and `Aquaria.Sim.Host.HeatersAndClimate` (the host's refusals). `Aquaria.Scenario.SliceTankHeater` gives the figures in §7.5.
  - In the game: `Aquaria.UI.Panels.EquipmentView` (the room, water and need texts, heater cards, swaps, every warning, and the water panel's temperature explanation and advice), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the heater chip, the equipment panel's buttons and confirmation), `Aquaria.World.Heater` (the drawn heater, fit and placement checks, swaps, the HUD's actions and refusals, save and load, and a version 7 save) and `Aquaria.World.HudPanelsAndPicking` (the panel cycle).
  - Content: `Aquaria.Content.ImportedEquipmentMatchesJson` (the heaters and their catalog against `Data/equipment.json`), `Aquaria.Content.HeaterLayoutIsCompact` (where it stands, its size and its clearances), and `Aquaria.Content.TankStartingState` (the setup's room, heat loss and heater, and their validation).
  - Saves: `Aquaria.Save.*`: version 8 saves the room, heat loss and heaters; version 7 saves load with a room as warm as their water, a fixed temperature until the tank sets its heat loss, and the setup's heater.
- Lights and air (M13):
  - Simulation: `Aquaria.Sim.LightAir.EquipmentActions` (installing, the timer over midnight and all day, the switch, swaps keeping the timer, switch and mode, refusals, validation), `Aquaria.Sim.LightAir.EnergyAndRunning` (light levels adding up and clamped, energy and running hours by mode), `Aquaria.Sim.LightAir.AirRaisesOxygenAndDrivesOutCo2` (the exchange rate with air, running airflow by light level, a dark tank with and without the pump), `Aquaria.Sim.Scenario.AirPumpDayAndNight` (the figures in §7.6) and `Aquaria.Sim.Host.LightsAndAirPumps` (the host's actions, setup lights and refusals). The plant, algae and carbonate tests run on tanks with a test light on the old 10:00–20:00 schedule.
  - In the game: `Aquaria.UI.Panels.EquipmentViewLightAndAir` (light and air pump cards, timer texts, swaps and warnings), `Aquaria.UI.Panels.AdviceForLightAndAir` (the water panel's oxygen and pH advice naming the air pump, the algae panel's long-day driver and advice), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the timer steps, the switch and its confirmation, the mode buttons, the swaps and the equipment chip) and `Aquaria.World.LightAndAir` (the drawn bar, stone and airline, the tank's light and bubbles, fish around the stone, aquascape items kept clear of it, fit refusals, swaps, the HUD's actions, save and load, and a version 8 save).
  - Content: `Aquaria.Content.ImportedEquipmentMatchesJson` (the lights and air pumps and their catalog against `Data/equipment.json`), `Aquaria.Content.LightAndAirLayoutIsCompact` (where the bar, stone, airline and pump go, their size and clearances), `Aquaria.Content.TankStartingState` (the setup's light and air pump, and their validation) and `Aquaria.Content.StartupMapHasConfiguredTank`.
  - Saves: `Aquaria.Save.*`: version 9 saves lights and air pumps; version 8 saves load with the setup's light and air pump.
- Automatic feeders (M15):
  - Simulation: `Aquaria.Sim.Feeder.Schedule` (making and checking schedules), `Aquaria.Sim.Feeder.FeedsOnceAtEachHour` (each feeding once a day for steps of 7 s to an hour, over midnight, the [start, end) rule, a feeder switched off), `Aquaria.Sim.Feeder.HopperRunsOut` (a short last feeding, missed feedings, the ledger, a refill), `Aquaria.Sim.Feeder.FeedsAsThePlayerDoes`, `Aquaria.Sim.Feeder.Actions` (the actions and swaps, refusals), `Aquaria.Sim.Feeder.Validation` (the state checks and sanitizing) and `Aquaria.Sim.Host.Feeders` (the host's actions, setup feeders and refusals).
  - In the game: `Aquaria.UI.Panels.EquipmentViewFeeder` (the card's texts, the schedule, portion and hopper helpers, every warning, swaps, and the water panel's feeder-aware advice), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the card's buttons and their actions) and `Aquaria.World.Feeder` (the drawn feeder, feedings shown as pellets under its drum and in the HUD, a missed feeding, the HUD's actions and refusals, swaps, save and load, a version 10 save, and other equipment kept clear of it).
  - Content: `Aquaria.Content.FeederLayoutAndFit` (the definition's validation, where the drum and clamp go, its fit and clearances, the setup's errors and warnings, the starting state), `Aquaria.Content.ImportedEquipmentMatchesJson` and `Aquaria.Content.StartupMapHasConfiguredTank` (the feeders, the catalog and the slice's feeder against the JSON).
  - Saves: `Aquaria.Save.*`: version 11 saves feeders; version 10 saves load with the setup's feeder.
- Equipment wear (M16):
  - Simulation: `Aquaria.Sim.Wear.Rates` (each kind's rate, the worn flow curve, days left, the clogged pump), `Aquaria.Sim.Wear.Step` (the service point and failure events for each kind, a failed filter, heater, air pump and sponge filter, a feeder jamming after its life and missing its feedings), `Aquaria.Sim.Wear.Service` (each kind made new, flows worked out again, refusals), `Aquaria.Sim.Wear.Validation` (the state checks and sanitizing) and `Aquaria.Sim.Host.Wear` (the host's action and taking lives for an old save).
  - In the game: `Aquaria.UI.Panels.EquipmentWear` (each card's condition row, status, warnings and advice, and the water panel's explanations of a failed part), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (the service buttons and their actions) and `Aquaria.World.EquipmentWear` (wear through the HUD's feedback, services and refusals, and a version 11 save taking its lives from the models).
  - Content: `Aquaria.Content.EquipmentLives` (the lives' validation) and `Aquaria.Content.ImportedEquipmentMatchesJson` (the lives against the JSON).
  - Saves: `Aquaria.Save.*`: version 12 saves lives and conditions; version 11 saves load as new.
- Economy (M17):
  - Simulation:
    - `Aquaria.Sim.Economy.Scores`: the reputation's multiplier, the fish and water scores.
    - `Aquaria.Sim.Economy.CareAndIncome`: care, deaths, partial days, no fish.
    - `Aquaria.Sim.Economy.DayClosesAtMidnight`: the first day closes at 15 h with its time-averaged scores; a whole second day.
    - `Aquaria.Sim.Economy.TallyEdges`: invalid steps, deaths adding up, a long step sampling only its own day, a stale tally.
    - `Aquaria.Sim.Economy.PayDay`: the funds, the reputation's move and weight, the bound, the records' limits.
    - `Aquaria.Sim.Economy.Validation`: the economy's and the tally's checks, and the tank's.
    - `Aquaria.Sim.Economy.HostPaysEachDay`: two tanks paid at midnight; the reputation following their average; the report's closed days.
    - `Aquaria.Sim.Economy.Spend` (M18): valid prices and charges, affordability, the funds and the record, free spending recorded nothing.
    - `Aquaria.Sim.Economy.Buy` (M18): an action run and paid only when the funds cover it and it succeeds; unknown tanks and invalid charges refused.
  - In the game:
    - `Aquaria.UI.Panels.FinanceView`: the panel's texts, today's factors, the projection, the advice for each weak factor, the records.
    - `Aquaria.UI.Hud.FinancePanel`: the coins chip, the toolbar button and the panel's widgets.
    - `Aquaria.World.Economy`: a day paid in the game, the HUD's feedback and panel, save and load.
    - `Aquaria.UI.Panels.Prices` (M18): the price texts, and the equipment, filtration, water and finance panels' prices against the funds.
    - `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (M18): unaffordable swaps, refills and services greyed out.
    - `Aquaria.World.Spending` (M18): every charge (swaps, a service, buffer, food, fresh media) paid in the game and recorded; refusals when short, with nothing changed; free actions staying free.
    - `Aquaria.Content.*` (M18): the prices' validation and the imported prices against the JSON.
    - `Aquaria.World.HudPanelsAndPicking`: Tab reaches the finance panel.
  - Saves: `Aquaria.Save.*`: version 13 saves the economy and each tank's tally; version 12 saves load with the starting coins and reputation.
- Objectives (M19):
  - Simulation:
    - `Aquaria.Sim.Objectives.Conditions`: each kind's condition and its parts, met and not, against a test tank (no filter, no schooling species).
    - `Aquaria.Sim.Objectives.Streaks`: holds adding and restarting, care days counted and restarted, the held fraction; the clog watch armed, kept through a gentle rinse, and lost when its filter is removed or when the sponge alone is rinsed under the tap or replaced.
    - `Aquaria.Sim.Objectives.Complete`: the reward paid once, clamped and recorded; nothing twice; an objective opened in a pass waits for the next.
    - `Aquaria.Sim.Objectives.Validation`: the specs, the set (duplicates, unknown requirements, cycles), the progression and the streaks.
    - `Aquaria.Sim.Objectives.Host`: the host stepping objectives for its tanks; an objective opened by a completion counting from the next step, with the same result in the reverse catalog order; care days at midnight; streaks kept with no objectives set and dropped for objectives no longer offered.
  - In the game:
    - `Aquaria.UI.Panels.Objectives`: the Goals panel's texts, conditions, progress, locked and completed entries, rewards and notes; values just short of their targets (bacteria, a hold, a cleaned load) never read as met; the weakest medium's bacteria.
    - `Aquaria.UI.Hud.GoalsPanel`: the chip, the toolbar button, the panel's widgets, and its progress bar redrawn as a hold goes on.
    - `Aquaria.World.Objectives`: a tank sending its catalog (kept by the subsystem), goals completing and paying once in the game, the HUD's feedback and panel, save and load.
    - `Aquaria.Scenario.SliceTankObjectives`: the slice's objectives completed by a diligent player at the pace in §7.12.
  - Content: `Aquaria.Content.ImportedObjectivesMatchJson` (the objectives and their catalog against `Data/objectives.json`) and `Aquaria.Content.StartupMapHasConfiguredTank` (the startup tank's catalog).
  - Saves: `Aquaria.Save.*`: version 14 saves the completed objectives and each tank's streaks; version 13 saves load with none complete.
- Unlocks and the encyclopedia (M20):
  - Simulation:
    - `Aquaria.Sim.Unlocks.Rules`: a rule's reputation and objectives against the progression; the highest reputation only rising, ignoring values that are not numbers and held at 100.
    - `Aquaria.Sim.Unlocks.Validation`: the rule's checks (range, prefix, duplicates, count, the catalog's objectives) and the progression's peak.
    - `Aquaria.Sim.Unlocks.Host`: the host raising the peak after a step, keeping it when the reputation falls, and a reward lifting it in its own step.
  - In the game:
    - `Aquaria.UI.Panels.Unlocks`: the requirement and reason texts, objective names, gathering a setup's locked offers, what a rise or a goal unlocks, and the announcement.
    - `Aquaria.UI.Panels.LockedOffers`: locked heater, light, filter and media swaps and construction cards; a fresh medium of the kind installed never locked; none locked without a progression.
    - `Aquaria.UI.Panels.Encyclopedia`: the list, counts, summaries, the fit (temperature, pH, tankmates both ways, group, water type), the facts of the species picked, every filter, and no tank or progression.
    - `Aquaria.UI.Hud.SpeciesPanel`: the toolbar button, the panel's widgets, its rows and filter buttons' actions, and a filter that leaves none.
    - `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` and `Aquaria.World.HudPanelsAndPicking`: locked swaps disabled; Tab reaching the Species panel.
    - `Aquaria.World.Unlocks`: locked swaps, media and items refused in the game with their reason; the Species panel's selection and filter; a goal's reward unlocking content, announced after the goal; a load locking again what its game had not unlocked, putting away a locked item in hand, and announcing nothing.
    - `Aquaria.World.UnlocksWithTwoTanks`: with another tank stepped first, the unlocks are still said after the tank in view's day message.
    - `Aquaria.Scenario.SliceTankObjectives`: when each of the slice's locked offers unlocks in the kept run (§7.13).
  - Content: `Aquaria.Content.SetupUnlocks` (each definition's rule, a goal the catalog lacks, no catalog at all, warnings for locked starting content and for a filter whose media unlock later, the species catalog), `Aquaria.Content.ImportedAssetsMatchJson` and `ImportedEquipmentMatchesJson` (the rules and the species catalog against the JSON) and `Aquaria.Content.StartupMapHasConfiguredTank` (the startup tank's species catalog).
  - Saves: `Aquaria.Save.*`: version 15 saves the highest reputation; version 14 saves load with it at the reputation saved, or 20 if that is lower.
- Buying fish (M21):
  - Simulation:
    - `Aquaria.Sim.Stocking.BuyAndRehome`: fish added as adults with new ids; refusals (unknown tank or species, no count, no room, a dead fish taking a place); rehoming leaving the undigested nitrogen as ammonia, with the nitrogen balancing a day later.
    - `Aquaria.Sim.Stocking.Load`: lengths, capacity, load and bands; dead fish and unknown species; no water or no rule; the room.
  - In the game:
    - `Aquaria.UI.Panels.EncyclopediaBuy`: the buy buttons (one, a group) and their prices against the funds; locked species; confirmations for an unsuitable species and for overstocking, without calling an overstocked tank unsuitable; the room; the stocking fact past 100%; no water; no tank.
    - `Aquaria.UI.Panels.FishRehome`: rehoming offered for living fish only.
    - `Aquaria.UI.Hud.SpeciesPanel` and `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions`: the buy and rehome buttons, disabled when refused, their actions, and their confirmations.
    - `Aquaria.World.BuyingFish`: buying from the HUD (paid, recorded, swimming); every refusal; rehoming; save and load; the room; the school started again when full.
  - Content: `Aquaria.Content.ImportedAssetsMatchJson` (the prices against the JSON) and `Aquaria.Content.DefinitionValidation` (a price out of range).
  - Saves: no new state. Bought fish are saved like any other fish (version 15).
- Installing and removing equipment (M22):
  - Simulation:
    - `Aquaria.Sim.Equipment.InstallAndRemove`: installs of each kind with their settings (a setpoint kept on the dial); refusals (unknown tank, invalid or used id, unusable models of each kind); a tank still to take parts from its setup taking the player's instead; a filter never removed; an unknown part or tank; a removed part's id usable again; a feeder's removal leaving the system's nitrogen unchanged; the tank still valid and stepping.
    - `Aquaria.Sim.Equipment.AirFollows`: a sponge filter's flow following its pump in and out, and a pump that runs while the lights are off following the light's removal.
  - In the game:
    - `Aquaria.UI.Panels.EquipmentInstall`: the install offers of each kind in a bare tank, their labels, prices, affordability, locks, fit problems and texts; a night pump's text in a dark and a lit tank; a new pump's mode beside a sponge filter; the remove tips of each kind.
    - `Aquaria.UI.Hud.EquipmentInstallAndRemove`: the install buttons and their actions, a button disabled when unaffordable, and the remove button's confirmation, armed again for another part when clicked after it.
    - `Aquaria.World.InstallingEquipment`: removing and installing each kind from the HUD (paid, recorded, drawn, in the fish's way); the refusals, an unaffordable install among them; a locked model; save and load with a part removed and with one installed; beside a sponge filter, its pump's removal stopping it and a new pump, set to run all the time, starting it again.
  - Content: `Aquaria.Content.ImportedEquipmentMatchesJson` (the air pumps' default mode against the JSON).
  - Saves: no new state (version 15).
- Aquarium formats and buying aquariums (M23):
  - Simulation:
    - `Aquaria.Sim.Economy.StockedTime`: only time with living fish is scored and paid; an empty tank neither earns nor moves the reputation, and the move is shared among stocked tanks only; a day whose fish all die is scored to its end; `GetReputationWeight` for one tank, tanks stocked all day, a tank stocked for minutes beside one kept all day, and tanks closing in other steps.
    - `Aquaria.Sim.Economy.BuyTank`: `StartAt` refusing a time that is not one and moving a new tank's clock, parts and care day; `BuyTank` refusing a shortfall, a charge for another tank, a registered tank and an invalid state, all without paying; a purchase registered and recorded at the room's time; the new tank's first day holding only the hours since it was bought, unstocked and unpaid.
  - Content:
    - `Aquaria.Content.ImportedTankFormatsMatchJson`: the format assets and catalog against `Data/tank_formats.json`, and the startup setup's geometry, format and catalog against `Data/tank_setup.json` (schema 2).
    - `Aquaria.Content.TankFormatValidation`: ids, texts, geometry, a missing, under-rated or ill-fitting filter, prices, unlock rules, the catalog, and a setup whose geometry differs from its format's.
  - In the game:
    - `Aquaria.Room.Layout`: the places' spacing and transforms.
    - `Aquaria.World.Room.BuyingTanks`: the room's own aquarium and catalog; locked, unsold, unaffordable formats and a full room refused without paying; a bought aquarium's place, size, filter, water, temperature, unseeded bacteria, empty equipment, and time in step with the room.
    - `Aquaria.World.Room.SaveAndLoad`: a load taking away an aquarium bought after the save, with its state and cost; a load setting a saved one up again in its place, with its state; the load notes telling of these once, without the per-tank notes; a save the room cannot set up refused, changing nothing (an unsold format, a placed tank's id, a bought tank in another place or of another format).
    - `Aquaria.World.Room.BrokenFormatsAndOrphanedTanks`: a format with broken data warned of by the room's tank, which still runs, and neither offered, bought nor loaded; a tank the room spawns with no state bought or loaded for it not running, and building none.
    - `Aquaria.UI.RoomView`: the Tanks panel's lists, sizes, contents, cycling advice, places, chip, summary, offers and notes.
    - `Aquaria.UI.Hud.TanksPanel`: the tank chip and the toolbar's Tanks button, the panel's texts, View, and Buy's confirmation; an unaffordable format's disabled button.
    - `Aquaria.World.Room.ViewingAndBuyingFromTheHud`: buying from the HUD (paid, in view, explained), a locked format refused, Page Down and Page Up cycling, View, construction mode left on switching, and the camera turning to the room's own aquarium when a load takes the one in view away.
  - Saves: `Aquaria.Save.*` (version 16 saves the bought aquariums, refuses bad entries, and loads a version 15 save with none).
- Cycling a new aquarium (M33):
  - Simulation:
    - `Aquaria.Sim.Cycling.Stages`: each stage from the bacteria and the readings, the target's limits (the target, half the media, and a stocked tank's fish), progress, each group judged on its own, a stopped filter's bacteria counted but taking no waste, and values that are not numbers.
    - `Aquaria.Sim.Cycling.FishWasteAndRoom`: a fish's waste against the simulation's feeding, the waste the target takes, and the room for fish of a mass.
    - `Aquaria.Sim.Cycling.EmptyTankCycles`: every format cycling on the advised food within 45 days and still cycled two weeks later; the Classic 100 unheated; an unfed tank not cycling (the figures in §7.17).
    - `Aquaria.Sim.Cycling.StockingWithinWhatTheBacteriaTake`: fish within the room keep ammonia and nitrite Safe; three times as many do not.
  - In the game:
    - `Aquaria.UI.RoomView`: the Tanks panel's text for each stage, empty and stocked, and for a stopped filter; the HUD's notice only on the change from cycling to cycled, and the stage it notes (catching up on the way stays cycling).
    - `Aquaria.UI.Panels.FilterView`: the card's status, maintenance and effects line while cycling, catching up and cycled.
    - `Aquaria.UI.Panels.WaterView`: the causes naming a group establishing or catching up, an empty tank's wait instead of a water change (not with its filter stopped), and buffer for low KH while it cycles.
    - `Aquaria.UI.Panels.EncyclopediaBacteria`: the Filter bacteria fact and the buys' confirmations for no media, cycling, a stopped filter while cycling and once cycled, catching up, cycled with room, a group past the room, a fish too large for an empty tank's bacteria, no room and many.
    - `Aquaria.UI.Panels.EquipmentViewFeeder`: a feeder in an empty tank.
    - `Aquaria.World.Room.ViewingAndBuyingFromTheHud`: a bought aquarium cycling; a load of it cycled saying nothing, even a step later; and from the nitrite stage through catching up to cycled, the HUD and the Tanks panel saying so.
    - `Aquaria.World.SoakKeeper`: the keeper feeding an empty tank the advised food.
  - Saves: no new state (version 16).
- Algae (M8), `Aquaria.Sim.Algae.*`: growth needs light and nitrogen; plants compete; capacity, seed and die-off; nitrogen balance with algae growing, dying and scrubbed; scrubbing; floating algae pass the filter, are diluted by water changes and cloud the water; tuning validation. `Aquaria.Scenario.SliceTankAlgae` gives the figures above. In the game: `Aquaria.UI.Panels.AlgaeView` (the algae panel and the water panel's clarity cause), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (its widget, chip and scrub action), `Aquaria.World.Plants` (algae drawn on load, scrubbing through the HUD) and `Aquaria.Save.*` (version 4 saves algae; version 3 saves load with clean glass).
