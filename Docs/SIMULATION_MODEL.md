# AQUARIA — Simulation Model

Status: **M9** (simulation core M1; plants M7; algae M8; fish health M9). Code lives in `Source/AquariaSim/`. Tests are in `Source/AquariaSim/Private/Tests/`.

The model is a deliberately simplified, explainable ecosystem. It is tuned for clear cause and effect, not laboratory accuracy. Values marked *placeholder* are balancing numbers, not husbandry advice. All of them live in one struct, `FAquariaSimTuning` ([AquariaSimTuning.h](../Source/AquariaSim/Public/AquariaSimTuning.h)).

---

## 1. Principles
- **Deterministic and frame-rate independent.** `FAquariaTankSimulator::Step()` is a pure function of state, tuning and step size. `FAquariaSimClock` turns real frame time into whole fixed steps.
- **Simulation is separate from presentation.** `AquariaSim` has no actors, rendering or UI. The game module reads its state and reports.
- **Mass-balanced nitrogen.** Every nitrogen flow is a transfer between pools, or is recorded in a ledger as entering or leaving the system.
- **No invalid state.** Processes cannot remove more than is present. A final validation pass corrects anything negative or non-finite, logs it, and records it (tests require zero corrections).
- **Explainable.** Each step returns an `FAquariaStepReport` (ammonia from fish, from decay, ammonia/nitrite oxidized, solids captured, oxygen used/exchanged, plant growth, uptake, oxygen and shed leaves, fish deaths and ammonia from rotting bodies) so the UI can say *why* a value changed.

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
| Light | 0..1 of the tank light's full intensity | Placeholder schedule, see §4 |
| Fish stress, health | 0..1 | Stress 0 calm .. 1; health 1 full .. 0 dead (M9) |

**Why nitrogen mass:** ammonia → nitrite → nitrate is then exactly 1:1, so mass balance is exact and testable. Compound units are for display only ([AquariaSimUnits.h](../Source/AquariaSim/Public/AquariaSimUnits.h)):
- Total ammonia (NH3 + NH4+) is shown **as NH3**: × 1.2159.
- Nitrite as NO2: × 3.2845.
- Nitrate as NO3: × 4.4266.

These factors come from molar masses. The ammonia display basis is a one-line change.

## 3. State
- **`FAquariaTankState`:**
  - Stable `TankId`, water, fish, filters, nitrogen ledger and simulated time.
  - A diagnostic counter of invalid-value corrections.
- **`FAquariaWaterState`:**
  - Volume, temperature, pH, and the masses of ammonia, nitrite, nitrate and dissolved oxygen.
  - Suspended degradable and inert particulates, and suspended organic N.
  - Floating algae (M8): their dry mass and the nitrogen they hold. They are kept apart from the particulates because filter sponges cannot catch them.
  - **Clarity (particulates and floating algae) is tracked separately from dissolved chemistry.**
- **`FAquariaFishState`:**
  - Stable `FishId`, species id, body mass and hunger (0 full .. 1 hungry).
  - Pending excretion: nitrogen from meals not yet released.
  - Stress (0 calm .. 1), health (1 full .. 0 dead) and what is harming it (M9).
- **`FAquariaTankSpecies`** (M9), the tank's species table, one entry per species: its tolerated temperature and pH ranges, adult body mass and length, the group size it needs (`SocialGroupMinimum`) and its aggression (0 peaceful, 0.5 semi-aggressive, 1 aggressive). Copied from the species' content when the tank starts or loads (`FAquariaSimulation::SetSpecies`), so `Step()` needs no content lookups; unlike filters, the table follows content changes. A fish whose species has no entry is judged on the water's chemistry and its hunger only.
- **`FAquariaDeadFish`** (M9), one per fish that died and is still in the tank: its `FishId` and species, its body mass, the dry mass still to rot and the nitrogen still in it, when it died and what stressed it most (the cause of death).
- **`FAquariaFilterState`:**
  - Stable `FilterId` and `TankId`, plus model values copied at installation.
  - Power, pump condition (0..1), current flow and energy used.
  - Media slots.
- **`FAquariaMediaSlotState`:**
  - Stable `SlotId` and the process (mechanical, biological or chemical).
  - Debris capacity, bio capacity, and trapped debris (degradable, inert, organic N).
  - Ammonia-oxidizing (AOB) and nitrite-oxidizing (NOB) bacteria maturity, each 0..1.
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
  - Invariant: *Δ system N = Δ (sources − sinks)*, where system N = water (including floating algae) + trapped debris + fish pending excretion + plants + plant litter + algae film + dead fish. Algae add no ledger entries: they only move nitrogen between pools inside the tank.

Filter model values are copied into the filter state at installation, which keeps `Step()` free of content lookups. They are saved with the filter and not refreshed from the data assets on load (M4): a saved filter keeps the values it was installed with, so tuning a model's data never changes an aquarium in progress. Replacing a filter with a newer model is a player action for Phase 4.

## 4. Time
`FAquariaSimClock` (defaults are placeholders):
- `StepSeconds` = 60 game seconds per step.
- `TimeScale` = 60 game seconds per real second.
- A real frame delta is clamped to `MaxRealDeltaSeconds` (0.25 s).
- At most `MaxStepsPerAdvance` (240) steps run per frame. Game time over that cap is dropped and counted in `DroppedSeconds`, so a pause or hitch never triggers a huge catch-up.
- Pause stops accumulation.

**Time of day** (M7): a game starts on day 1 at 09:00 (`AquariaUnits::StartHourOfDay`), and `AquariaUnits::HourOfDay` gives the hour at any game time. The tank light runs on a daily timer: on at `LightsOnHour` (10:00) and off at `LightsOffHour` (20:00), at `LightIntensity` (1.0) while on. A schedule may run over midnight; equal hours mean the light never comes on. These are *placeholders* until lights are equipment (Phase 4).

## 5. Step order (one fixed step of Δt)
The order follows Technical Architecture §5 and avoids double counting.

1. **Fish.**
   - **Stress and health** (M9), judged on the water at the start of the step. Each stressor is 0..1:
     - ammonia: total ammonia as NH3 × the toxicity factor, ramping from `FishAmmoniaStressStartMgPerL` (0.25) to full at `FishAmmoniaStressFullMgPerL` (2.0). Only free ammonia (NH3) is toxic, and its share of total ammonia rises steeply with pH and temperature: the factor is that share ÷ its share at pH 7 and 25 °C (Emerson et al.: pKa = 0.09018 + 2729.92/T in kelvin). It is 0.63 at pH 6.8 and about 9.5 at pH 8;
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
   - Respiration oxygen demand: `FishOxygenUseMgPerGramPerHour` × mass × Δt.
2. **Decomposition.**
   - Degradable particulates decay in the water *and in filter media*: fraction 1 − e^(−k·Δt), with k = `OrganicDecayPerDay`.
   - The organic N they hold becomes ammonia.
   - Plant litter rots at its own rate, `PlantLitterDecayPerDay` (0.1), all of it (no inert share); its nitrogen becomes ammonia.
   - Dead fish (M9) rot at `DeadFishDecayPerDay` (0.5): that share of each body's remaining mass and nitrogen per day, the nitrogen as ammonia. A body rotted down to `DeadFishGoneFraction` (5%) of its dry mass is gone, the rest rotting at once (the report lists it as rotted away). A 2 g fish left in the tank releases its 60 mg N within about 6 days.
   - Oxygen demand: `DecayOxygenUseMgPerMg` × mass decomposed.
   - *Trapped waste keeps releasing ammonia until the media are cleaned.*
3. **Plants** (M7) **and algae** (M8). Plants, per plant, with M its dry mass and F its full-grown dry mass:
   - **Growth** (dry mg) = `MaxGrowthPerDay` × light × temperature × nitrogen × room × M × Δt, where each factor runs from 0 (stops growth) to 1:
     - light = L/(L + `LightHalfSaturation`) while the light is on (L its level), 0 while it is off;
     - temperature = 1 within the plant's range, falling linearly to 0 over `PlantTemperatureFalloffC` (5 °C) outside it;
     - nitrogen = N/(N + `PlantNitrogenHalfSaturationMgNPerL`), with N = ammonia + nitrate in mg N/L (0.2 mg N/L gives half speed);
     - room = 1 − M/(`PlantMaxFullness` × F), with `PlantMaxFullness` 2.0, so growth slows as a plant fills in and stops at twice full size.
   - **Uptake** = growth × the plant's `NitrogenFraction`, taken from ammonia first and then nitrate. When the water holds less than all the plants need, every plant's growth is scaled down by the same share, so no pool goes negative.
   - **Oxygen:** growth releases `PlantOxygenPerDryMassMg` (1.2) mg O2 per mg grown, added to the water; respiration uses `PlantRespirationMgO2PerGramPerHour` (0.3) mg O2 per g of plant per hour, day and night, and joins the oxygen demand of step 5.
   - **Shedding** = (`PlantLeafTurnoverPerDay` (0.01) × M + `PlantOvergrowthSheddingPerDay` (0.05) × max(M − F, 0)) × Δt, from the mass before this step's growth. Shed leaves take their share of the plant's nitrogen and settle on the substrate as litter (step 2). They do not cloud the water or reach the filter.
   - An untrimmed plant in good conditions overgrows until growth meets shedding: about 1.44 × full size for a fast plant (`MaxGrowthPerDay` 0.3), whose growth from half to full size takes about 15 days.

   Algae (M8) come in two pools: a **film** on the glass and decor (`AlgaeFilmMg`) and **floating algae** in the water (`SuspendedAlgaeMg`, "green water"). Each grows logistically, with A its mass and C its capacity:
   - **Growth** (dry mg) = max rate × light × nitrogen × plants × (A + seed × C) × (1 − A/C) × Δt, never past C. The seed term stands for spores that are always present, so a clean tank still grows algae.
     - light = L/(L + `AlgaeLightHalfSaturation` (0.3)) while the light is on, 0 while it is off;
     - nitrogen = N/(N + K), with N = ammonia + nitrate in mg N/L and K = 3 mg N/L for the film and 5 for floating algae. Algae need far richer water than plants (K = 0.2) to grow fast, so plants win at low nitrate;
     - plants = 1/(1 + plant dry mass per litre ÷ `AlgaePlantHalfSuppressionMgPerL` (140)): plants compete for light and nitrogen, and 140 mg of plants per litre halves the algae's pace;
     - film: max rate `AlgaeFilmMaxGrowthPerDay` 1.6, capacity `AlgaeFilmCapacityMgPerL` 3 mg/L (full coverage), seed 1%;
     - floating algae: max rate `AlgaeGreenMaxGrowthPerDay` 1.5, capacity `AlgaeGreenCapacityMgPerL` 20 mg/L, seed 0.1%.
   - **Nitrogen:** growth takes `AlgaeNitrogenFraction` (7%) of its mass in nitrogen, from the same pools as plants (ammonia first, then nitrate). When the water holds less than plants and algae need together, all of them grow less by the same share.
   - **Oxygen:** growth releases `AlgaeOxygenPerDryMassMg` (1.2) mg O2 per mg; respiration uses `AlgaeRespirationMgO2PerGramPerHour` (0.3) per g per hour, day and night.
   - **Die-off**, from the step's starting mass: fraction 1 − e^(−loss·Δt), with loss `AlgaeFilmLossPerDay` 0.05 for the film and `AlgaeGreenLossPerDay` 0.2 for floating algae. Dead film settles as litter (step 2); dead floating algae become degradable particulates, which the sponge can catch. Each takes its share of the pool's nitrogen.
   - The panel's growth rate is the net rate for a thin film: max rate × (light hours ÷ 24) × the factors − loss (`GetAlgaeFilmNetGrowthPerDay`). Positive, a thin film doubles in ln 2 ÷ rate days.
4. **Filtration**, per filter:
   - **Flow** = nominal × pump condition × (1 − `MaxCloggingFlowLoss`·load^`CloggingFlowExponent`) × media resistance.
     - Load is the mechanical debris ÷ capacity, from 0 to 1.
     - Flow is 0 when unpowered and is never negative.
   - **Pass fraction** (well-mixed tank): p = 1 − e^(−flow·Δt/V). This is the share of tank water that passes through the filter during the step.
   - **Mechanical** media work in series:
     - A medium captures p_remaining × `MechanicalCaptureEfficiency` × (1 − `CloggedCaptureEfficiencyLoss`·load) of each particulate pool.
     - Capture is limited by the medium's remaining capacity.
     - It moves solids from water to media and removes no dissolved compounds.
     - Floating algae pass through (M8): they are too fine for sponges.
   - **Biological** (Monod kinetics):
     - The rate of ammonia → nitrite is Σ(capacity·AOB maturity) × T-factor × pH-factor × O2/(O2+K_O2) × NH4/(NH4+K_NH4).
     - That rate is limited by the ammonia passing through (ammonia·p) and by available oxygen.
     - Nitrite → nitrate works the same way with NOB maturity.
     - Oxygen use is 3.43 mg O2 per mg N for ammonia and 1.14 for nitrite (standard stoichiometry).
     - **Nitrate is never removed by nitrification.**
   - **Bacterial growth**, per medium:
     - dM/dt = growth × T·pH × substrate availability × (M + `MaturitySeed`) × (1 − M) − `StarvationDecayPerDay` × M × (1 − availability).
     - Availability is substrate/(substrate + K), or 0 when there is no flow.
     - AOB grows faster than NOB (`AobGrowthPerDay` 0.25 vs `NobGrowthPerDay` 0.18). That's why nitrite peaks after ammonia.
   - **Chemical media:** stored in the data model, no effect yet (Phase 4).
5. **Oxygen.**
   - Respiration (fish and plants) and decomposition consume oxygen, never more than is present. Decomposition continues without oxygen (anaerobic, simplified).
   - Then surface gas exchange relaxes oxygen toward saturation: O2 → Sat − (Sat − O2)·e^(−K·Δt).
     - K = `BaseReaerationPerHour` + `FlowReaerationPerTurnover` × turnovers per hour.
     - Saturation is a standard cubic fit, about 8.2 mg/L at 25 °C.
6. **Validate.** Advance time, then clamp any negative or non-finite values. Each correction is logged and recorded.

Factors: T-factor = `NitrificationTemperatureCoefficient`^(T − 25 °C), clamped to 0.05..1.6. The pH factor is 1 at pH ≥ 7.0 and falls linearly to 0.1 at pH ≤ 6.0.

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
- **CleanMedia(method):**

| Method | Debris removed | Bacteria lost |
|---|---|---|
| Gentle rinse in tank water | 80% | 10% |
| Rinse under tap water | 95% | 60% |
| Replace | 100% | 100% |

Discarded debris nitrogen is recorded as removed. Cleaning a sponge harms only the bacteria living on that sponge.

- **RemoveDeadFish** (M9) takes every dead fish out of the tank. The nitrogen still in the bodies leaves the system (a ledger sink); the ammonia they already released stays in the water. The fish panel's "Remove dead fish" button and advice reach it through `FAquariaSimulation::RemoveDeadFish(TankId)`.
- **SetSpecies** (M9) adds or replaces species table entries. The tank actor sends one entry per stocked species, from its content, when the tank starts and after every load. `FAquariaSimulation::SetSpecies` refuses an invalid or repeated entry, changing nothing.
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
- 226.8 L at 25 °C and pH 6.8 (pH 6.8 slows nitrification to 82%).
- 20 fish, 60 g in total.
- An established compact canister: sponge 40 and rings 400 mg N/day of bacteria, sponge debris capacity 4000 mg.
- The Feed command four times a day (08:00, 12:00, 16:00 and 20:00 on the game's clock, which starts at 09:00), 300 mg each, which is the full daily ration. Fish eat all of it.
- No other maintenance.

Design intent for this tank: when kept properly it reads "zero" ammonia and nitrite, meaning below 0.25 mg/L (the first step above zero on typical hobby test kits). Oxygen stays above 5 mg/L. Mistakes show up as numbers on that same scale.

| Situation | Result |
|---|---|
| Kept for 30 days | Ammonia peaks at 0.061 mg/L (as NH3) and nitrite at 0.15 mg/L (as NO2); the lowest oxygen is 5.46 mg/L, just before the light comes on, with the sponge clogged. Nitrate reaches 26 mg/L (as NO3) by day 30 and keeps rising (34 without plants). |
| Kept for 30 days: the sponge | 49% clogged on day 10, 84% on day 21, full by day 30; flow falls from 700 to 70 L/h. The full sponge stops capturing particulates, so clarity drops to 64% on day 30 while ammonia and nitrite stay safe. |
| Kept for 30 days: algae (M8) | A light film covers 3% of the glass on day 21 and 10% on day 30; floating algae leave the water 99% clear. With a 30% water change every week, the film reaches 6% by day 30. |
| Filter unpowered for 3 days | Ammonia reaches 0.60 mg/L as NH3, 10× the powered tank's peak. No nitrification and no capture: clarity falls to 51%. Oxygen is lower without surface agitation. Bacteria fade slowly (97% left). |
| Power back on | Ammonia is safe again within a day. Nitrite peaks at 0.50 mg/L 0.4 days later and is safe again within a day. |
| Gentle sponge rinse on day 30 | Flow goes back to 644 L/h and bacteria stay at 82–83%. No ammonia or nitrite spike, and the water is clear within a day. |
| Tap-water rinse of the rings on day 30 | Filter bacteria drop to 39%. Nitrite rises to 0.36 mg/L, visible on a test kit, and ammonia to 0.14 mg/L (2.3× the untouched tank's). |

The figures are with the slice's 12 plants (M7), planted full-grown and never trimmed: plants take up nitrogen (nitrate is a quarter lower than without them), add oxygen by day and use it at night, and their shed leaves rot into ammonia. Until M7 the feedings counted hours from the start of the game rather than the clock; on the clock they fall in the light hours, when plants take up the ammonia they release.

**Algae (M8, from `Aquaria.Scenario.SliceTankAlgae`).** The same tank, fed and otherwise untouched unless stated:

| Situation | Result |
|---|---|
| Planted (the slice), fed only | Glass film 10% on day 30; floating algae 99% clear. |
| Planted, a 30% water change every week | Glass film 6% on day 30. |
| No plants, fed only | Nitrate 34 mg/L on day 30. Glass film 28% on day 21 (scrub advised from 25%) and 75% on day 30. Floating algae take over once nitrate is high: the water is 96% clear of algae on day 30, 77% on day 45 and 29% on day 60 (green water). |
| No plants, a 30% water change every week | Nitrate stays near 16–22 mg/L. Glass film 57% on day 30, but the water never turns green (lowest algae clarity 97%). |
| Recovering from day 60 (green, no plants): replant, rinse the sponge, scrub, and change 50% of the water every week | Floating algae fall from 56% clear to 97% clear in 21 days. Young plants hold the film back less than full-grown ones, so the glass needs scrubbing again (10% → 46% in 21 days), and the sponge clogs again within a week on the scrubbed film and the dead floating algae. |
| Scrubbing the day-30 bare tank (75% coated) | 459 mg of algae come loose and clarity falls from 61% to 40%. With the sponge rinsed, the water is 95% clear six hours later; with a full sponge, it stays at 43%. |

The intent: a planted, fed tank grows a little film that a scrub every few weeks keeps down; a bare tank with rising nitrate grows algae fast, and green water is the late sign of nitrogen left to build up. Water changes alone keep the water clear but not the glass; plants are what slow the film.

### 7.2 Fish health (M9, default tuning)
| Situation | Result |
|---|---|
| The slice tank kept for 30 days (all §7.1 runs, with or without plants, also the 60-day bare tank turning green) | No fish dies; health stays at 1.00. Stress stays at 0 when kept, and reaches 0.17 in the bare tank by day 60 as nitrate passes 40 mg/L: below the recovery threshold, so it does no harm. |
| Slice filter unpowered for 3 days | Ammonia reaches 0.60 mg/L as NH3; at pH 6.8 that is 0.38 mg/L of effective ammonia, so stress reaches 0.07 and no fish is harmed. |
| A new tank cycling with 10 fish, left alone (`Aquaria.Sim.Scenario.NewTankSyndrome`) | All 10 fish die of ammonia poisoning between days 10.7 and 11.3, as ammonia nears its day-14 peak (0.81 mg N/L, about 1.0 mg/L as NH3, at pH 7.2). |
| The same tank, with a 50% water change on any day a test reads ammonia or nitrite at 0.25 mg/L or more | No fish dies and none loses health, at the cost of 49 water changes in 60 days: fish-in cycling is hard work, which is why the slice's filter starts established. |
| A group of 6, never fed (`Aquaria.Sim.Scenario.Starvation`) | Lowest health 0.57 on day 3; the first fish starves on day 6. |

The intent: a kept tank never harms its fish, a filter outage of a few days is a warning rather than a massacre, and the classic beginner's mistakes (a new tank stocked at once, fish left unfed) kill fish on a timescale the player can see coming in the fish panel and the water readings.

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

## 8. Simplifications (intentional, gameplay-first)
- The tank is well mixed, and there is no settling of particulates onto the substrate. Shed plant leaves are the exception: they settle as litter, which is not drawn, not cleanable yet (substrate vacuuming arrives with maintenance) and not removed by water changes.
- Food is eaten instantly when offered: the simulation decides at the moment of feeding which fish eat how much. The visible pellets and the fish chasing them (M2) only show that outcome and never change the simulation.
- Fish physiology uses shared tuning values. Species data supplies each fish's body mass, which scales its ration, waste and respiration.
- Temperature and pH are inputs: no heater, ambient drift, or acidification by nitrification yet.
- Fish health (M9) is one health value and one stress value per fish, driven by the stressors of §5 step 1. There are no diseases, parasites or injuries, no growth or ageing, no breeding, no species-specific sensitivity (every species shares the stress thresholds; species differ by their tolerated ranges, group size, size and temperament) and no acclimatization. Stressors combine as independent probabilities. Harassment depends only on aggression and adult length, not on numbers, hiding places or territory. Nitrate harms slowly and late. Resilience only slows health loss, not recovery. A fish that dies sinks straight down in the view and rests on the bottom or on whatever it lands on, plants included.
- Nitrogen leaves the tank only through water changes, cleaning, retention in fish tissue, and trimmed or removed plants. There's no denitrification.
- Plants (M7) are limited by light, temperature, nitrogen and room only: no CO2, phosphate, iron or other nutrients, no plant death or melting, and no propagation or runners. Every plant is lit equally (no shading, no depth), and the light is a fixed daily schedule until lights are equipment. A plant item's obstacles, picking and construction checks use its placed size, not its grown size; it is drawn taller or shorter (√fullness, quantized to 2%, between 30% and 125% and below the water surface). Undoing the removal of a plant replants it young, at `NewPlantFullness`, not at the size it had. A plant's full size scales with the square of its item's scale.
- There's no wear on media or pumps over time. Pump condition and power are set directly, for example by fault events.
- Decomposition doesn't depend on oxygen.
- Algae (M8) are two pools, a film and floating algae, with no species (no hair algae, diatoms or cyanobacteria). They depend on light, nitrogen and plant competition only: no temperature effect, no phosphate, no CO2. Film capacity scales with the water's volume, not the glass area. There is no UV clarifier, blackout or algae-eating fish yet: UV and lights as equipment arrive in Phase 4, and the light schedule is not yet a player lever. The film is drawn as a green tint on the side glass and back panel, and floating algae as a green water surface (quantized to 2%). The blockout tank has no front pane, so the view into the tank is never tinted. This is unverified on screen: rendering needs a GPU machine.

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

- The simulation stores nitrogen masses; the panel converts them to the units a test kit shows (`GetAmmoniaMgPerL` and its siblings).
- Temperature and pH are rated against every species in the tank, and the least tolerant species decides. An empty tank uses a general tropical range: 22–28 °C and pH 6.5–8.0.
- **Clarity is appearance, not chemistry.** It is particle clarity × algae clarity ÷ 100, where particle clarity = 100·e^(−suspended solids per L ÷ `ClaritySolidsScaleMgPerL`) and algae clarity = 100·e^(−floating algae per L ÷ `ClarityAlgaeScaleMgPerL` (4 mg/L)) (M8). The water panel names the cause: green with floating algae when algae clarity alone is below the hazy threshold, cloudy with particles when particle clarity alone is, and both when both or neither alone are. The algae panel uses the same rule (green water from algae clarity below the threshold); its other thresholds (film coverage 5%, 25% and 60%, a green tint below 97% algae clarity, growth slow below 0.05 and fast from 0.15 a day) are presentation constants in `AquariaAlgaeView.h`. It is Caution ("hazy") below 85% and never Danger, and it is left out of the overall water band: clear water can still be toxic, and cloudy water need not be.
- A reading that is not a number is Unknown. The overall band is the worst reading; it is Unknown only if some reading is unknown and every other one is Safe.
- Trends compare the newest sample with one at least 2 game hours older (nitrate: 12 hours), within a small tolerance per reading. The panel records a sample every 10 game minutes and keeps the last 24 hours. The history is presentation only and is not saved.

## 9. Deferred, and where it lands
- Chemical media (targets, capacity, saturation, exhaustion warnings): Phase 4.
- Plants: done in M7 (growth, light schedule, nitrogen uptake including nitrate, oxygen, shedding, trimming), with the limits listed in §8. Algae: done in M8 (film and floating algae, plant competition, scrubbing, green water), with the limits listed in §8. Fish health and stress: done in M9, with the limits listed in §8. Alkalinity and pH drift (M10): Phase 3.
- Heater, lights as equipment (replacing the placeholder schedule), oxygenation, pump and media wear, equipment faults: Phase 4.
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
| 10–11 Chemical media | Deferred (Phase 4) |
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
- Algae (M8), `Aquaria.Sim.Algae.*`: growth needs light and nitrogen; plants compete; capacity, seed and die-off; nitrogen balance with algae growing, dying and scrubbed; scrubbing; floating algae pass the filter, are diluted by water changes and cloud the water; tuning validation. `Aquaria.Scenario.SliceTankAlgae` gives the figures above. In the game: `Aquaria.UI.Panels.AlgaeView` (the algae panel and the water panel's clarity cause), `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` (its widget, chip and scrub action), `Aquaria.World.Plants` (algae drawn on load, scrubbing through the HUD) and `Aquaria.Save.*` (version 4 saves algae; version 3 saves load with clean glass).
