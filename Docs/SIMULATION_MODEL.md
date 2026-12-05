# AQUARIA — Simulation Model

Status: **M1** (simulation core, no visuals). Code lives in `Source/AquariaSim/`. Tests are in `Source/AquariaSim/Private/Tests/`.

The model is a deliberately simplified, explainable ecosystem. It is tuned for clear cause and effect, not laboratory accuracy. Values marked *placeholder* are balancing numbers, not husbandry advice. All of them live in one struct, `FAquariaSimTuning` ([AquariaSimTuning.h](../Source/AquariaSim/Public/AquariaSimTuning.h)).

---

## 1. Principles
- **Deterministic and frame-rate independent.** `FAquariaTankSimulator::Step()` is a pure function of state, tuning and step size. `FAquariaSimClock` turns real frame time into whole fixed steps.
- **Simulation is separate from presentation.** `AquariaSim` has no actors, rendering or UI. The game module reads its state and reports.
- **Mass-balanced nitrogen.** Every nitrogen flow is a transfer between pools, or is recorded in a ledger as entering or leaving the system.
- **No invalid state.** Processes cannot remove more than is present. A final validation pass corrects anything negative or non-finite, logs it, and records it (tests require zero corrections).
- **Explainable.** Each step returns an `FAquariaStepReport` (ammonia from fish, from decay, ammonia/nitrite oxidized, solids captured, oxygen used/exchanged) so the UI can say *why* a value changed.

## 2. Internal basis and units
| Quantity | Internal unit | Notes |
|---|---|---|
| Time | seconds of game time | Rates name their unit (`..._PerDay`, `..._PerHour`) |
| Volume / flow | L, L/h | |
| Ammonia, nitrite, nitrate | **mg of nitrogen (mg N)**, total in tank | Concentrations are mg N/L internally |
| Organic nitrogen in particulates | mg N | Bound to the degradable fraction |
| Dissolved oxygen | mg O2, total in tank | |
| Particulates (solids) | mg dry mass | Split into *degradable* and *inert* |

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
  - **Clarity (particulates) is tracked separately from dissolved chemistry.**
- **`FAquariaFishState`:**
  - Stable `FishId`, species id, body mass and hunger (0 full .. 1 hungry).
  - Pending excretion: nitrogen from meals not yet released.
- **`FAquariaFilterState`:**
  - Stable `FilterId` and `TankId`, plus model values copied at installation.
  - Power, pump condition (0..1), current flow and energy used.
  - Media slots.
- **`FAquariaMediaSlotState`:**
  - Stable `SlotId` and the process (mechanical, biological or chemical).
  - Debris capacity, bio capacity, and trapped debris (degradable, inert, organic N).
  - Ammonia-oxidizing (AOB) and nitrite-oxidizing (NOB) bacteria maturity, each 0..1.
- **`FAquariaNitrogenLedger`:**
  - Sources: food, basal excretion, source water.
  - Sinks: retained by fish, water changes, discarded debris.
  - Diagnostics: the sanitize correction.
  - Invariant: *Δ system N = Δ (sources − sinks)*, where system N = water + trapped debris + fish pending excretion.

Filter model values are copied into the filter state at installation, which keeps `Step()` free of content lookups. M4 (save/load) will decide whether to refresh them from data assets on load.

## 4. Time
`FAquariaSimClock` (defaults are placeholders):
- `StepSeconds` = 60 game seconds per step.
- `TimeScale` = 60 game seconds per real second.
- A real frame delta is clamped to `MaxRealDeltaSeconds` (0.25 s).
- At most `MaxStepsPerAdvance` (240) steps run per frame. Game time over that cap is dropped and counted in `DroppedSeconds`, so a pause or hitch never triggers a huge catch-up.
- Pause stops accumulation.

## 5. Step order (one fixed step of Δt)
The order follows Technical Architecture §5 and avoids double counting.

1. **Fish.**
   - Hunger += `HungerRisePerDay`·Δt.
   - Pending excretion is released as ammonia with time constant τ (`ExcretionTimeConstantHours`): released = pending·(1 − e^(−Δt/τ)).
   - Basal excretion: `BasalExcretionMgNPerGramPerDay` × body mass × Δt. This is a ledger source.
   - Respiration oxygen demand: `FishOxygenUseMgPerGramPerHour` × mass × Δt.
2. **Decomposition.**
   - Degradable particulates decay in the water *and in filter media*: fraction 1 − e^(−k·Δt), with k = `OrganicDecayPerDay`.
   - The organic N they hold becomes ammonia.
   - Oxygen demand: `DecayOxygenUseMgPerMg` × mass decomposed.
   - *Trapped waste keeps releasing ammonia until the media are cleaned.*
3. **Filtration**, per filter:
   - **Flow** = nominal × pump condition × (1 − `MaxCloggingFlowLoss`·load^`CloggingFlowExponent`) × media resistance.
     - Load is the mechanical debris ÷ capacity, from 0 to 1.
     - Flow is 0 when unpowered and is never negative.
   - **Pass fraction** (well-mixed tank): p = 1 − e^(−flow·Δt/V). This is the share of tank water that passes through the filter during the step.
   - **Mechanical** media work in series:
     - A medium captures p_remaining × `MechanicalCaptureEfficiency` × (1 − `CloggedCaptureEfficiencyLoss`·load) of each particulate pool.
     - Capture is limited by the medium's remaining capacity.
     - It moves solids from water to media and removes no dissolved compounds.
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
4. **Oxygen.**
   - Respiration and decomposition consume oxygen, never more than is present. Decomposition continues without oxygen (anaerobic, simplified).
   - Then surface gas exchange relaxes oxygen toward saturation: O2 → Sat − (Sat − O2)·e^(−K·Δt).
     - K = `BaseReaerationPerHour` + `FlowReaerationPerTurnover` × turnovers per hour.
     - Saturation is a standard cubic fit, about 8.2 mg/L at 25 °C.
5. **Validate.** Advance time, then clamp any negative or non-finite values. Each correction is logged and recorded.

Factors: T-factor = `NitrificationTemperatureCoefficient`^(T − 25 °C), clamped to 0.05..1.6. The pH factor is 1 at pH ≥ 7.0 and falls linearly to 0.1 at pH ≤ 6.0.

## 6. Player actions (applied immediately)
- **Feed(food mg).** Hungry fish eat in proportion to appetite (hunger × `DailyRationFractionOfBodyMass` × body mass). Of the eaten nitrogen:
  - 30% is retained in fish tissue (a ledger sink);
  - 15% leaves in feces, which become particulates;
  - 55% becomes pending ammonia excretion.

  Uneaten food becomes particulates.
- **ApplyWaterChange(fraction).**
  - Dilutes every dissolved and suspended pool by the fraction.
  - Replacement water is at tank temperature, oxygen-saturated, and carries `SourceWaterNitrateMgNPerL` of nitrate.
- **CleanMedia(method):**

| Method | Debris removed | Bacteria lost |
|---|---|---|
| Gentle rinse in tank water | 80% | 10% |
| Rinse under tap water | 95% | 60% |
| Replace | 100% | 100% |

Discarded debris nitrogen is recorded as removed. Cleaning a sponge harms only the bacteria living on that sponge.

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

## 8. Simplifications (intentional, gameplay-first)
- The tank is well mixed, and there is no settling of particulates onto the substrate.
- Food is eaten instantly when offered. Fish movement and visible eating are presentation (M2).
- Fish physiology uses shared tuning values. Species-specific values arrive with species data.
- Temperature and pH are inputs: no heater, ambient drift, or acidification by nitrification yet.
- Toxicity of free ammonia (NH3, which depends on pH and temperature) and fish health and stress effects are not modelled yet.
- Nitrogen is removed only by water changes, cleaning, and retention in fish tissue. There's no plant uptake or denitrification yet.
- There's no wear on media or pumps over time. Pump condition and power are set directly, for example by fault events.
- Decomposition doesn't depend on oxygen.

## 9. Deferred, and where it lands
- Chemical media (targets, capacity, saturation, exhaustion warnings): Phase 4.
- Plants (nutrient uptake, including nitrate), algae, alkalinity and pH drift: Phase 3.
- Heater, lights, oxygenation, pump and media wear, equipment faults: Phase 4.
- Fish health, stress, ammonia and nitrite toxicity, compatibility: M3 and Phase 3.
- Save/load of all of this state (versioned, stable IDs already in place): M4.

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
| 16 Save/load | M4 |

Additional tests:
- Frame-rate independence and bounded catch-up.
- Mechanical filtration does not change dissolved ammonia.
- No flow means no nitrification.
- Oxygen recovers faster with filter flow.
- Feeding changes hunger and waste.
- Unit conversions and tuning validation.
- Whole-system scenarios: nitrogen mass balance, validity under stress (including 1-hour steps), and the new-tank cycle.
