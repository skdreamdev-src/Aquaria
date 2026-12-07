# AQUARIA — Art Direction and Asset Pipeline

## 1. Art direction
A beautiful, artistic aquarium simulator with rich aquatic life and a calm premium presentation. It can be stylized-realistic rather than strictly photorealistic. The player should want to pause and admire the tank.

## 2. Composition rules
- Aquarium is the hero.
- Keep the main tank at roughly 75% of the gameplay composition.
- UI is subtle and elegant.
- No people or visitors in concept imagery.
- No giant industrial filtration room or huge filtration installation.
- Equipment should be compact, credible, and tucked into the tank design or a small equipment view.
- Avoid cluttered, unreadable HUD panels.

## 3. Aquarium visual ingredients
- Layered substrate with natural variation.
- Carefully composed rocks and driftwood.
- Foreground, midground, and background plants.
- Fish with distinct silhouettes, coloration, scale, and movement.
- Volumetric light and restrained god rays.
- Water caustics, subtle particles, believable glass reflections.
  *Status (M27, M28): caustics and particles are in, both made in code (`TECHNICAL_ARCHITECTURE.md` §11, *Water effects*): a decal of a tileable pattern generated at start, two copies drifting across each other, and instanced specks and bubbles. The material is built by `Scripts/Editor/BuildEffects.py`. Their look (opacity 0.35, a 24 cm tile, the specks' colour and sizes) is a first pass, not yet judged on screen. Judged on screen in M28 (`Scripts/Capture.ps1`, this machine's integrated chip): the M27 decal, which blended what it fell on toward its pale tint, showed nothing on the lit sand. It now adds light (emissive, 60 at full strength against the sand's light) and fades on steep faces, and the ripples show faintly on the sand and stones. The side glass and the water's surface have a lit, Fresnel material (`M_AquariaGlass`): clear straight on, catching the light at the edges. The exposure is held to EV100 5–8 and the tank's light set to 30 cd per level, so the lit aquarium stands out of the dim room without washing out. Still to do: the bubbles show as small dark dots rather than bright ones (not yet looked into); god rays, the water's surface and the front glass are later polish.*
- Natural gradients and depth cues.
- Avoid excessive bloom that obscures fish or plants.

## 4. Fish asset requirements
- Species-specific silhouette and fin proportions.
- Clean topology and deformation loops.
- Skeletal rig or suitable procedural deformation.
- Tail and fin motion that feels fluid.
- Turning, acceleration, braking, hovering, and schooling behavior.
- LODs and sensible material complexity.
- Avoid obvious repeated clones; use variation in size, markings, and behavior.

## 5. Plant and hardscape assets
- Modular plant groups with variation.
- Natural pivot placement.
- LODs for dense foliage.
- Rocks and driftwood should have believable scale and material variation.
- Use instancing for repeated plants/rocks where possible.
- Maintain consistent naming and collision conventions.

## 6. Blender workflow
1. Create source assets in Blender.
2. Apply transforms and verify scale.
3. Set pivots/origins intentionally.
4. Validate normals, UVs, material slots, and collision needs.
5. For fish, validate rig and animation in a small test export.
6. Export a small test FBX (or another verified Unreal-compatible format).
7. Import into Unreal and verify scale, skeleton, materials, and animation.
8. Only then batch export.
9. Keep `.blend` sources, textures, and exports in organized folders.
10. Record export settings in the repository.

## 7. Naming convention examples
- `SM_Rock_Granite_A_01`
- `SM_Driftwood_Branch_B_01`
- `SK_Fish_Angelfish_Adult`
- `ABP_Fish_Angelfish`
- `MI_Fish_Scale_Blue`
- `DA_Species_Angelfish`
- `DA_Filter_Canister_Medium`
- `DA_FilterMedia_CeramicRings`

## 8. UI art
- Prefer iconography with clear labels.
- Use typography hierarchy and spacing.
- Keep panels translucent only where readability remains strong.
- Use natural accents and restrained cyan highlights.
- Avoid tiny decorative text that cannot be read at normal game resolution.
