# AQUARIA — Game Design Document

## 1. High concept
AQUARIA is a single-player aquarium management simulator for Windows PC. Players create beautiful aquatic habitats, choose compatible fish and plants, maintain water quality, install and service equipment, and grow a collection of thriving aquariums. The central reward is watching a carefully designed living environment flourish.

## 2. Design pillars
1. **Aquarium first:** the aquarium is the star; the interface never overwhelms it.
2. **Care has consequences:** feeding, stocking, filtration, temperature, and maintenance influence ecosystem health.
3. **Creative freedom:** players compose rocks, substrate, driftwood, plants, lighting, and decorations.
4. **Readable simulation:** complex systems are translated into clear causes, warnings, and recommendations.
5. **Progress through mastery:** new species, equipment, tank sizes, and design tools unlock as players learn.
6. **Calm, rewarding presentation:** graceful fish movement, gentle sound, rich visuals, and satisfying feedback.

## 3. Audience and platform
- Platform: Windows PC.
- Primary controls: mouse and keyboard.
- Single-player first; do not design online multiplayer as a launch requirement.
- Accessibility: scalable UI, color-independent status cues, remappable key bindings where practical, subtitles for any spoken content, pause controls, and adjustable camera motion.

## 4. Core loop
1. Select or build an aquarium.
2. Choose substrate, hardscape, plants, equipment, and lighting.
3. Cycle and stabilize the water.
4. Introduce compatible fish.
5. Feed and observe behavior.
6. Monitor water parameters and equipment condition.
7. Maintain filters, remove waste, trim plants, and resolve issues.
8. Earn currency/reputation/objective progress.
9. Unlock new species, equipment, tank formats, and creative options.
10. Improve the aquarium and repeat.

## 5. Player experience
The game should feel like a blend of creative aquascaping and accessible ecosystem management. The player should be able to admire the aquarium without UI, then open a compact management layer when needed. Avoid constant alarm spam; use escalating, contextual warnings.

## 6. Primary gameplay modes
### Aquarium view
- Large live aquarium with orbit, pan, and zoom.
- Select fish, plants, equipment, and tank objects.
- Contextual quick actions: feed, inspect, clean glass, toggle lights.
- Minimal persistent HUD.

### Construction mode
- Place and rotate substrate, rocks, driftwood, plants, equipment, and decorations.
- Ghost preview, collision/placement feedback, undo/redo.
- Grid snapping optional; free placement for organic aquascaping.
- Tank bounds and equipment access zones must be respected.
- Provide camera presets and a top/side view for precision.

### Management mode
- Tabs for Overview, Fish, Water, Filtration, Equipment, Plants, and Finance.
- Show trends and actionable explanations, not just numbers.
- Allow player to inspect what caused a parameter to change.

### Collection and research
- Species encyclopedia with habitat, diet, size, temperament, water ranges, social needs, and care difficulty.
- Unlocks based on player progression and successful husbandry.

## 7. Aquarium construction
- Tank dimensions, shape, glass thickness appearance, stand, lid, and background.
- Substrate layers: sand, gravel, soil, decorative mixes.
- Hardscape: rocks and driftwood with rotation and scale constraints.
- Plants: foreground, midground, background, floating, epiphyte categories.
- Decorations: restrained, optional, and compatible with tank theme.
- Equipment: compact internal, hang-on-back, or canister filters; heater; lighting; pump; oxygenation; feeder.
- Placement should support snapping but not force a rigid grid for organic layouts.
- Validate tank volume and equipment capacity.

## 8. Fish system
Each fish is an individual entity with:
- Stable persistent ID.
- Species ID and optional name.
- Age/life stage, size, health, hunger, stress, energy, and condition.
- Preferred temperature and pH range, oxygen needs, water quality tolerance.
- Diet, feeding response, temperament, swimming zone, activity period.
- Schooling/social requirements and compatibility rules.
- Position, orientation, movement state, and habitat preferences.

### Fish behavior
- Wander within suitable swimming zones.
- Avoid tank walls, hardscape, and other fish.
- Seek food during feeding.
- School with same-species or compatible groups where configured.
- Rest or reduce activity when stressed or at low energy.
- Respond to water quality, crowding, lighting, and aggressive tankmates.
- Use animation blending and procedural motion to avoid mechanical movement.

### Compatibility
Compatibility is a data-driven score with explainable factors:
- temperature and pH overlap,
- adult size and predation risk,
- aggression/territorial behavior,
- schooling needs,
- swimming zone competition,
- water flow and habitat requirements.
Do not rely on one simplistic “compatible” boolean.

## 9. Plants and aquascaping
Plant data includes species, growth rate, light requirement, nutrient demand, CO2 preference, height, spread, propagation, and water parameter tolerance.
- Plant growth occurs on simulation intervals, not every frame.
- Lighting and nutrients influence growth.
- Plant health influences visual condition and may affect nutrient uptake.
- Trimming and replanting are player actions.
- Algae can emerge from imbalance; avoid making it a random punishment.

## 10. Ecosystem and water quality
Track at minimum:
- Temperature (°C)
- pH
- Ammonia (mg/L; define whether reported as NH3/NH4 total in the game)
- Nitrite (mg/L)
- Nitrate (mg/L)
- Dissolved oxygen (mg/L)
- Suspended particulate load / clarity
- Organic waste load
- Alkalinity/hardness may be introduced in a later milestone
- Plant health and algae pressure

Simulation should be understandable and intentionally simplified. Avoid false realism: biological filtration converts ammonia to nitrite and then nitrate; it does not make nitrate disappear. Nitrate reduction requires water changes, plant uptake, or a specifically modeled denitrification process.

## 11. Equipment
- Filters: sponge, internal, hang-on-back, canister, sump (optional advanced tier).
- Heaters and chillers (later).
- Lighting: intensity, spectrum preset, photoperiod.
- Pumps and circulation.
- Air pumps / oxygenation.
- Auto feeders.
- CO2 system (advanced planted tank feature).
Equipment has footprint, placement rules, power use, condition, noise (optional gameplay), and maintenance requirements.

## 12. Economy and progression
- Currency earned through objectives, aquarium quality, research tasks, and milestones.
- Unlocks: tank sizes, fish species, plants, filter media, equipment tiers, themes, and decorations.
- Avoid pay-to-win or real-money systems as a baseline.
- Reputation should reward healthy, coherent aquariums and consistent care rather than excessive fish stocking.
- Use a soft-failure design: poor care creates recoverable challenges and learning opportunities, not abrupt game over.

## 13. Objectives and scenarios
Examples:
- Establish a stable nitrogen cycle.
- Maintain water quality within target ranges for a period.
- Create a planted community aquarium.
- Keep a schooling species in an appropriate group.
- Improve clarity without destabilizing biological filtration.
- Diagnose a clogged filter.
- Establish a healthy planted tank with balanced lighting and nutrients.

## 14. Audio and atmosphere
*Status (M26): every sound is made in code, so none needs a licence: the water's wash and slow swell; a filter's motor hum (rougher as its pump wears) and the water running back from it, both silent when it stops; the air stone's bubbles, faster with more air; food landing; a feeder's drum; and quiet button sounds and chimes for problems and reports. Each aquarium's sounds come from their equipment and fade with distance, so its neighbours are heard faintly. The Settings panel has a master volume, one each for the water and bubbles, the equipment and the interface, and Mute. No plant or room ambience yet, and nothing is verified by ear (`TECHNICAL_ARCHITECTURE.md` §11, *Sound*).*
*Status (M27): the water shows what the simulation holds, quietly. Specks of suspended matter drift in it, a few in clear water and many in cloudy water, carried round by the filter's flow along the tank and still when the filter stops. Bubbles rise from the air stone at the rate heard. The light's ripples shimmer on the bottom, the rocks, the plants and the fish while the light is on, dimmer in murky or green water, moving faster when the flow or the bubbles stir the surface. Every effect is made in code (no textures or particle assets to license), and none is a meter: the panels still give the numbers. Nothing has been looked at on screen yet.*
- Gentle water ambience, filter hum at low level, subtle bubbles, plant/room ambience.
- Distinct UI sounds kept quiet and non-intrusive.
- Fish and equipment audio should be spatially subtle.
- Provide volume sliders and mute controls.

## 15. Camera and controls
- Orbit, pan, zoom, focus selected object.
- Optional cinematic camera preset.
- Construction controls with rotate, move, scale where allowed, duplicate, delete, undo, redo.
- Keyboard shortcuts must be discoverable and remappable where practical.
- Provide a one-click “hide UI” aquarium showcase mode.

## 16. Launch scope recommendation
Start with one room, one tank, three fish species, a small plant and hardscape set, one compact filter, basic water chemistry, feeding, and save/load. Expand only after this vertical slice is stable and enjoyable.
