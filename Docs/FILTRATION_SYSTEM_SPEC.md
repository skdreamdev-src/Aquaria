# AQUARIA — Mandatory Filtration System Specification

## 1. Design goal
Filtration must be a meaningful, understandable, maintainable gameplay system. It must not be a decorative object that merely adds a generic water-quality bonus.

## 2. Three filtration processes
### Mechanical
Captures suspended particles and particulate waste.
- Inputs: suspended solids and particulate waste.
- Outputs: reduced water turbidity/particle load and increased debris retained in media.
- Media: sponge, floss, filter pads, fine mechanical layers.
- Failure modes: clogging, reduced flow, bypass, overdue cleaning.
- Important distinction: mechanical filtration improves clarity but does not directly remove dissolved ammonia, nitrite, or nitrate.

### Biological
Supports bacteria that convert toxic nitrogen compounds.
- Simplified process: ammonia -> nitrite -> nitrate.
- Rate depends on mature active media, oxygen, flow, temperature, pH suitability, and available substrate.
- New media requires cycling/maturation time.
- Aggressive cleaning, drying, or certain treatments may reduce bacterial activity.
- Biological media: ceramic rings, porous sintered media, bio balls, moving-bed media.
- Nitrate is not removed by ordinary nitrification. Model water changes, plant uptake, or optional denitrification separately.

### Chemical
Selective adsorption or treatment of specific dissolved compounds.
- Examples: activated carbon and specialized resins.
- Each media type has target compounds and capacity.
- Saturated media becomes ineffective and needs replacement or regeneration if the game supports it.
- Do not represent chemical media as universally removing every contaminant.

## 3. Filter types
Initial options:
- Sponge filter: compact, gentle flow, biological support, air-pump dependency.
- Internal filter: compact all-in-one unit, easy placement.
- Hang-on-back: medium capacity, external body, accessible media.
- Canister filter: higher capacity, external compact unit with hoses.
Later/advanced:
- Sump system, moving-bed reactor, modular specialist filters.

The primary visual design should show compact equipment. Do not make a giant industrial filtration facility the centerpiece.

## 4. Filter data model
Each filter instance should track:
- stable_id
- filter_model_id
- tank_id
- installation_position
- nominal_flow_lph
- current_flow_lph
- rated_tank_volume_l
- mechanical_capacity
- biological_capacity
- chemical_capacity
- pump_condition
- power_w
- noise_level (optional)
- clogging
- leak/failure state
- maintenance_due
- media_slots[]

Each media slot:
- media_definition_id
- process_type
- condition_percent
- saturation_percent
- bacterial_maturity_percent (bio media)
- retained_debris (mechanical media)
- target_compounds (chemical media)
- installed_timestamp

## 5. Flow model
Actual flow should respond to:
- nominal pump flow,
- pump condition,
- clogging,
- head/placement penalty where relevant,
- media resistance,
- power state.

Use a transparent simplified equation and tune it through tests. Example design placeholder:
`effective_flow = nominal_flow * pump_health_factor * (1 - clogging_penalty) * media_resistance_factor`
Clamp to a valid range. Do not let a clogged filter create negative flow.

## 6. Biological processing
Use a simplified rate model:
- Determine available ammonia and nitrite substrate.
- Calculate processing capacity from active mature bio-media.
- Apply environmental suitability multipliers.
- Consume ammonia and produce nitrite; consume nitrite and produce nitrate.
- Limit processing by available substrate and oxygen.
- Track conversion consistently to avoid creating or destroying arbitrary mass.
- Document whether the game uses nitrogen mass or compound mass as its internal basis.

## 7. Mechanical processing
- Reduce suspended particle load based on flow and media efficiency.
- Increase retained debris/saturation.
- As media loads, flow and capture efficiency may decline.
- Cleaning restores mechanical capacity but should not automatically destroy biological bacteria if the same media is not biologically active.
- If a combined sponge serves both roles, cleaning should reduce some bio activity depending on cleaning method.

## 8. Chemical media
- Store target contaminants and finite capacity.
- Apply a bounded removal effect to the configured target.
- Saturation rises with use.
- Warn the player before exhaustion.
- Replacement should be a deliberate maintenance action.

## 9. Maintenance and failures
Potential events:
- clogged intake,
- clogged mechanical pad,
- worn pump,
- disconnected power,
- broken impeller,
- media exhausted,
- leak (later feature),
- bio-media dried or over-cleaned.

Maintenance actions:
- rinse mechanical media in a safe, simplified way,
- replace mechanical pad,
- replace chemical media,
- inspect/repair pump,
- restore power,
- replace or reseed biological media.

Never make cleaning every filter medium identical. Provide contextual guidance.

## 10. Player-facing UI
Compact filter panel:
- Filter model and tank assignment.
- Current flow in L/h.
- Flow status.
- Mechanical condition / debris load.
- Biological activity / maturity.
- Chemical media remaining.
- Power use.
- Maintenance actions and warnings.
- Short explanation of how this filter is affecting water quality.

The panel should be elegant and compact. Equipment visual should be secondary to the aquarium.

## 11. Balancing guidance
- Healthy filter capacity should scale with tank volume and bioload.
- Over-filtering should generally be safe but may create excessive flow for delicate species.
- Under-filtration should create gradual, diagnosable water-quality deterioration.
- Avoid sudden unexplained collapse unless there is a clear failure event.
- Make biological cycling a teachable progression rather than an arbitrary waiting gate.

## 12. Required tests
1. Filter installation assigns to correct tank.
2. Flow begins when powered and valid.
3. Clogging reduces flow.
4. Mechanical filtration reduces suspended solids.
5. Mechanical media accumulates debris.
6. Biological media maturation increases nitrification capacity over time.
7. Ammonia conversion produces nitrite.
8. Nitrite conversion produces nitrate.
9. Biological filtration does not directly remove nitrate.
10. Chemical media removes only configured target compounds.
11. Chemical media loses effectiveness when saturated.
12. Pump failure stops or reduces flow.
13. Cleaning restores mechanical capacity.
14. Aggressive bio-media cleaning reduces bacterial activity.
15. Water changes dilute dissolved compounds according to modeled rules.
16. Save/load preserves filter and media state.
