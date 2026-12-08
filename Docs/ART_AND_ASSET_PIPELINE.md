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
  *Status (M27, M28): caustics and particles are in, both made in code (`TECHNICAL_ARCHITECTURE.md` §11, *Water effects*): a decal of a tileable pattern generated at start, two copies drifting across each other, and instanced specks and bubbles. The material is built by `Scripts/Editor/BuildEffects.py`. Their look (opacity 0.35, a 24 cm tile, the specks' colour and sizes) is a first pass, not yet judged on screen. Judged on screen in M28 (`Scripts/Capture.ps1`, this machine's integrated chip): the M27 decal, which blended what it fell on toward its pale tint, showed nothing on the lit sand. It now adds light (emissive, 60 at full strength against the sand's light) and fades on steep faces, and the ripples show faintly on the sand and stones. The side glass and the water's surface have a lit, Fresnel material (`M_AquariaGlass`): clear straight on, catching the light at the edges. The exposure is held to EV100 5–8 and the tank's light set to 30 cd per level, so the lit aquarium stands out of the dim room without washing out. Still to do: god rays, the water's surface and the front glass are later polish.*
  *Status (M40): the bubbles, dark dots until now, are bright, clear beads (an additive material: a bright rim and a highlight). The ripples fade by the scene's own normal rather than one worked out across the screen, which drew bright dots along every outline. The sand, the backdrop, the equipment and a fill light are described in §9, *The tank's setting*.*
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

*Status (M39): each of the six species has one generated mesh with its markings, drawn instanced (one instance per fish) and bent by its material in a wave from the snout to the tail, from each fish's tail phase. There is no rig: the swim already turns, banks, speeds and slows each fish, and the bend is the only deformation. One level of detail (at most 4,504 triangles). Fish of a species share a mesh and a size; their behaviour and their tail's phase differ. How it works: §9, *The fish*.*

## 5. Plant and hardscape assets
- Modular plant groups with variation.
- Natural pivot placement.
- LODs for dense foliage.
- Rocks and driftwood should have believable scale and material variation.
- Use instancing for repeated plants/rocks where possible.
- Maintain consistent naming and collision conventions.

*Status (M37): the hardscape has its art: three river stones, three lava rocks, two slate slabs and two driftwood branches, drawn instanced, each placed item one of its item's meshes. They have one level of detail each (at most 20,480 triangles; small in the frame and few), and no collision: the game picks items and steers fish by their shapes. The plants have theirs (M38): two meshes each of Vallisneria, Amazon sword, Java fern and a dwarf carpet, drawn from both sides and swaying in the water; reduced motion stills them. The fish have theirs (M39, §4). The tank's setting (M40) follows. How the art is made: §9.*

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

*Status (M37): the art is generated by scripts run in Blender rather than modelled by hand; §9 describes the pipeline, its recorded export and import settings, and the test-asset check made before the first batch.*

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

## 9. The pipeline as built (M37–M41)
The game's art is generated. Each mesh is built from a seed by a Python script that runs in Blender (Blender 5.3, headless); none is modelled by hand, bought or downloaded, so all of it is original, can be reviewed as code and can be made again. The scripts (`Scripts/Art/Blender`) are the source. The `.blend` a generator saves (`Saved/Art`) is for looking at, not for editing.

**Steps**, from the repository root:
1. `powershell -ExecutionPolicy Bypass -File Scripts\RunBlender.ps1 -Script Scripts\Art\Blender\MakeScape.py` writes the hardscape's `Art/Export/Scape/<name>.fbx` and `<name>.json` (add `-Only <name>,<name>` for some meshes); `MakePlants.py` writes the plants' beside them (M38), `MakeFish.py` the fish's to `Art/Export/Fish` (M39), and `MakeEquipment.py` the equipment's to `Art/Export/Equipment` (M41). `RunBlender.ps1` finds Blender from `-BlenderExe`, else `AQUARIA_BLENDER`, else the newest under `Program Files\Blender Foundation`, and exits 1 unless the generator logs `[AQUARIA] <Script> OK`.
2. `powershell -ExecutionPolicy Bypass -File Scripts\RunEditorScript.ps1 -Render -Script Scripts\Editor\ImportArt.py` builds the art materials and the motion collection, and imports the meshes into `/Game/Aquaria/Art/<Kind>` (`Scape`, `Fish`, `Equipment`). The equipment's meshes draw with `M_AquariaEquipment`, which `Scripts/Editor/BuildEffects.py` builds: run it first.
3. `powershell -ExecutionPolicy Bypass -File Scripts\RunEditorScript.ps1 -Script Scripts\Editor\ImportContent.py` gives the items their meshes (an item's `meshes` in `Data/scape_items.json`) and the species theirs (a species' `visual.mesh` in `Data/species.json`; `null` draws the placeholder).

A step leaves what has not changed as it is, so running it again changes no file. A generator does not rewrite an FBX whose geometry is unchanged (FBX files carry their export time). `ImportArt.py` skips a mesh whose geometry hash (its record's, kept in the asset's metadata) matches and whose set-up is right.

**Conventions**
- Units and axes: 1 Blender metre is 100 cm in Unreal. Blender +X is Unreal +X, Blender +Y is Unreal −Y, and Z is up in both. This was checked with an asymmetric test mesh before the first batch export (`DEVELOPMENT_LOG.md`, M37).
- An item's mesh is made in its placeholder shape's 100 cm box, pivot at the centre, inside that shape's envelope: the sphere, the upright or lying cylinder, the cone (point up) or the box. The game sizes and places it exactly as it did the shape (`AquariaScapePlacement::GetShapeTransform`). The fish's obstacles, picking and the placement rules use the shape, so they and the saves are the same with the art as without it. A lying item's mesh stands along Z like the engine's cylinder; the game rolls it onto the item's width.
- Colour is per vertex: the albedo in RGB, and the roughness in alpha (0.25–0.95 mapped to 0–1). There are no textures yet; the meshes carry simple projected UVs for later.
- One material per kind of art, named by a mesh's record (`"material"`, `"scape"` when there is none): `M_AquariaScape` (opaque, lit, used with instanced meshes) for the hardscape, `M_AquariaPlant` for the plants (M38): the same colour and roughness, drawn from both sides, and swaying (below), and `M_AquariaFish` for the fish (M39): the same again, drawn from both sides, and bending (below).
- A plant is authored in centimetres from its item's size (`base_size_cm` in `Data/scape_items.json`) and put into the unit box. Its leaves are thin strips folded along the midrib, each fitted into the shape by leaning it less or, if that is not enough, shortening it. How far each vertex sways, 0 at the roots and up to 1 at the tips, is in a second UV channel named `Sway` (its U).
- A fish is authored 1 Blender unit (100 cm) long in the fish's own frame (X forward, its snout toward +0.5; Y right; Z up; the pivot at its centre), from its species' proportions in `Data/species.json`. The game scales it uniformly to the species' length (`AquariaFishBodyPlan::ComputeArtTransform`). How far along the fish a vertex is, u = 0.5 − x (0 at the snout, 1 at the tail's tip), is in a second UV channel named `Bend` (its U).
- Names: `SM_<Kind>_<Family>_<NN>`, such as `SM_Rock_River_01`, `SM_Driftwood_Branch_02` and `SM_Plant_Vallisneria_01`; a fish is `SM_Fish_<Species>`, such as `SM_Fish_NeonTetra`; an equipment part `SM_EQ_<Part>`, such as `SM_EQ_HeaterTube`.
- A mesh has at most 25,000 triangles, one level of detail, no Nanite (the basic shapes it replaces had none, and this machine's D3D11 renderer has none) and no collision.
- An item may have several meshes. Each placed item shows the one its id picks (`AquariaScapePlacement::GetMeshVariant`, a hash of the id), so it keeps its look through saves, and its construction ghost shows that look. A plant's ghost and selection marker are its shape (M38): its leaves are single sheets, which the one-sided marker material would draw by halves, and a still copy would cut through its swaying leaves.

**Export settings** (`FBX_SETTINGS` in `Scripts/Art/Blender/aquaria_art.py`):
- the selected mesh only;
- unit scale applied (`FBX_SCALE_UNITS`), forward −Z, up Y;
- smoothing by face, modifiers applied;
- vertex colours as sRGB;
- no leaf bones, no animation.

**Import settings** (`Scripts/Editor/ImportArt.py`). This engine's import applied the project's defaults over the task's own settings: Nanite came out on, and a convex collision hull was made. So the script sets every mesh up after its import and then checks it:
- Nanite off;
- the file's normals (not recomputed), with tangents computed;
- no lightmap UVs and no collision;
- the art material alone;
- bounds within the box, and one level of detail.

**The plants' sway (M38).** `M_AquariaPlant` moves each vertex by its `Sway` share of a slow current, along the floor:
- offset = Sway × 1.6 cm × weight × (sin φ, 0.5 sin(1.7 φ + 1.3), 0), where φ = 1.1 rad/s × the material's time + the world position · (0.045, 0.03) per cm (`PLANT_SWAY_*` in `ImportArt.py`). The wave travels across the tank, so neighbouring plants move a little apart, and the second, smaller sine keeps the motion from looking like a metronome.
- The time is the world's, not the simulation's: the plants sway at the same pace at any game speed, and while the simulation is paused, as the fish swim on.
- Sway is the one value of `MPC_AquariaMotion` (1). `UAquariaWaterEffectsComponent` sets it to 0 under reduced motion, which stops every plant at its modelled shape, and back to 1 when that setting is turned off. The component holds the collection: a world forgets the values of a collection that is unloaded, and a packaged game would unload it when no plant material holds it.
- A plant grows by the game stretching its mesh upward, as it did its shape; the sway is in world centimetres and does not stretch with it.
- The sway takes a leaf a little outside the item's shape (the fish, which steer by the shape, may brush its tips), but never through the glass. The placement rules keep an item's footprint 0.5 cm from the glass (`AquariaScapePlacement::GlassClearanceCm`). `MakePlants.py` scales each leaf's sway down, the whole leaf together so it keeps its motion, until none of its vertices could come nearer the glass than 1 mm, at the item's smallest scale, wherever it stands and however it is turned (`Plant.limit_sway`). Its record keeps the reach it allowed for (`sway_reach_cm`, 1.8 cm at sway 1), and `ImportArt.py` stops if the material would move a vertex further (1.6 × |(1, 0.5)| = 1.79 cm). Java ferns and carpets keep all their sway; Vallisneria and sword leaves that reach their shape's edge keep about a quarter to a half of it.

**The fish (M39).** Each species has one mesh, drawn in place of its placeholder (a sphere body and a cone tail fin) by the school's instanced meshes, one instance per fish.
- The bend: `M_AquariaFish` moves each vertex sideways (the mesh's Y) by L × s × (0.04 + 0.26 u²) × sin(φ − 2.4 u), where L is the mesh's 100 cm, u its `Bend`, φ the fish's tail phase and s the sine of its species' tail swing. The wave runs from the snout to the tail: the head barely moves, the tail most. The constants are `AquariaFishBodyPlan`'s `ArtBend*`, held in the material as the scalar parameters `BendHead`, `BendTail` and `BendWave` (the game sets none; the test reads them). The offset is turned into the world by the instance's transform, so it scales with the fish.
- φ and s are each instance's custom data 0 and 1, which the school writes every frame (`UAquariaFishSchoolComponent::UpdateArtCustomData`). A dead fish's s is 0: it lies straight. Data 2 and 3 hold the values the fish was drawn with at the last frame: the material bends the last frame's position with them (`PreviousFrameSwitch`), so the motion vectors anti-aliasing and motion blur use follow the bend. A fish just added has no last frame, so its own values stand in.
- The swim keeps a fish clear of the glass, the sand, the surface and the aquascape by bounds worked out for its placeholder: how far any point reaches from its centre, along it, up or down as it swims level and banks, and as it lies dead on its side (`AquariaFishBodyPlan::GetMaxExtentFraction`, `GetMaxAxialExtentFraction`, `GetLevelHalfHeightCm`, `GetRestingHalfHeightCm`). `MakeFish.py` checks every vertex against them at the species' proportions, bent as far as the material bends it at the species' swing, and keeps it 0.2% of the length inside. So the art changes nothing the swim keeps clear, and the saves are unchanged. In effect a fish, its fins included, keeps within its placeholder's height and width, so its fins are a little smaller than a real fish's.
- A mesh's record keeps what it was checked for: its species, length, proportions, tail swing and the bend's constants. `ImportArt.py` stops if the record's bend is not the material's. `Aquaria.Art.FishMeshes` fails if the species' proportions or swing have changed since: run `MakeFish.py` and the import again.
- The bounds a fish mesh is culled by reach as far to each side as its tail can bend at its species' swing (plus 0.5 cm), so a bent tail is never cut off at the edge of the view.
- Painting: the colours are painted per vertex from where a vertex is along the fish and around its section. A section's vertices are spaced evenly along its outline, so its flanks, where the stripes run, have as many as its back and belly.
- Fins are single sheets, drawn from both sides. Eyes are small domes with a pupil and an iris ring.
- A species with no mesh, or one whose mesh cannot be loaded, is drawn as the placeholder in its body and fin colours; the school says once which mesh did not load.
- Reduced motion does not still the fish: they swim as before, and the bend is their swimming.
- Each fish a little different (M43): drawn at 88–100% of its species' length (most near 100%) and a little lighter or darker (its colours × 0.88–1.06; little above 1, so a white fin barely clips), both fixed by its id, so it keeps them through saves. `M_AquariaFish` multiplies the colour by the instance's custom data 4. A fish is never drawn bigger than its species: the swim's clearances are its species' adult ones.

**The equipment (M41).** Twelve meshes, one for each part that has its own look (`Tank/AquariaEquipmentArt.h` maps a layout's part to its mesh): the canister's body and pump head, an intake strainer (the canister's and the hang-on-back's), the internal filter's body, the sponge filter's sponge, the hang-on-back's box, the heater's tube and head, the light bar, the air pump's body and stone, and the feeder's drum. Hoses, pipes, cables, the airline, clamps and lift tubes stay the cylinders they were: a cylinder is what they are.
- Each mesh is made inside the engine cylinder it replaces (the "upright" shape: radius 50 cm, 100 cm long along Z, centred), and the layout's transform sizes it exactly as it sized the cylinder. So the fish's obstacles, the fit checks and the saves, all measured from the layouts, are unchanged. A part lying along the tank's width (the light bar, the pump, the stone, the feeder, the hang-on-back's box) has its Z along the tank's +Y, its +Y down and its X the tank's depth: its underside is authored at +Y. Its record's shape is "upright" too: the table below says "upright, laid" for these.
- A boxy body is narrower than its round cylinder, so where a part meets something a small piece reaches out to the cylinder's edge: the internal filter's outlet housing (where its nozzle starts), the hang-on-back's rail against the back glass and the socket its intake tube comes down into, the light bar's brackets down to the rim, and the air pump's feet down to the shelf and its outlet on its back, where the airline comes in. The light rests on the side glass: where the bar ends short of the middle of the glass's top, its layout runs a thin arm (a cylinder) from under each end along the rim to there.
- Colour: a part's colour and finish still come from its instance (`AquariaEquipmentLook`: the model's `BodyColor`, a glass tube's gloss). The mesh carries only grey shades per vertex (white keeps the look; greys darken grooves, slots, seams, clips and dials), which `M_AquariaEquipment` decodes from sRGB and multiplies in. The engine cylinder has no vertex colours, which read as white, so a part drawn as a cylinder keeps its look unchanged.
- Drawn in game worlds only: the tank keeps one instanced mesh per equipment mesh, made when first needed, beside each drawing's cylinders. The editor's preview keeps the cylinders, as it keeps the aquascape's shapes. A mesh that cannot be loaded is drawn as its cylinder, and the tank says so once.

**The materials' versions.** `ImportArt.py` keeps each material's graph version in its metadata: a number raised by hand when a graph's wiring changes, and a hash of the constants it is built from, so a changed constant rebuilds the material by itself. The plant material's includes the scape graph's (it is built on it) and the motion collection's token, so a collection made again rebuilds it. A material is rebuilt in place, so the meshes that use it keep it.

**A finding: deleting a material's nodes.** This engine's `delete_all_material_expressions` removes only about half of a graph's nodes per call. Each rebuild in place had left orphans (`M_AquariaScape` carried one from M37's rebuild). `ImportArt.py` now deletes until none is left, records how many nodes its build made, and rebuilds a material holding any other number.

**A finding: vertex colours.** The colours reach the shader as the FBX's bytes. Blender writes them sRGB-encoded. The import keeps them so: its FBX reader decodes them and the mesh build encodes them again. The vertex factory does not decode them. The material therefore decodes them itself (a power of 2.2); without that step they draw washed out.

**Checks**
- `MakeFish.py` checks every fish vertex against the swim's bounds, as above.
- Each generator checks that every mesh lies inside its envelope (0.2% of the box allowed) and faces outward, by a positive signed volume. A tube built inside out once drew as a flat, striped ribbon.
- `Aquaria.Art.ScapeMeshes` checks what was imported against the generators' records (`Art/Export/<Kind>/<name>.json`) and the items:
  - each mesh is made for its item and shape;
  - every vertex is inside the envelope (0.25 cm allowed);
  - the colours vary and lie within 0–1, and a colour is drawn for every vertex;
  - the triangles are the generator's, within the budget;
  - the set-up above holds;
  - the import is of the export as it is now (the geometry hash);
  - nothing is made or imported that no item draws.
  - the plants (M38): their material is two-sided and moves its vertices, by the motion collection's Sway (1 by default); their meshes draw with it and carry the sway channel (identified by its V, one value throughout), their lowest centimetre of the box does not sway, something of them sways at least 0.1, and no vertex could sway into the glass at the item's smallest scale (its record's reach and glass clearance, which must be the placement rules').
- `Aquaria.Art.FishMeshes` checks the fish material (two-sided, bending, its three parameters equal to the code's constants, and its wiring: the phase from custom data 0 and 2, the swing from 1 and 3 scaled to the mesh's 100 cm, u from UV channel 1, sines of period 2π, the offset from the instance's space to the world's, and since M43 the colour times custom data 4, the tone, 1 by default) and each species' mesh (a species may have none, and is then drawn as the placeholder) against its record: made and checked for the species' current length, proportions and swing and for the code's bend; the set-up above; the `Bend` channel (u = 0.5 − x, its V one value throughout); every vertex, bent as far as it bends, within the swim's bounds (0.1% of the length allowed for rounding), banked up to 20° and rolled dead from 0° to 90°; bounds that hold the bent fish; varied colours; the geometry hash. `Aquaria.World.FishArt` checks that the school draws a species with its art (one instance per fish, the fish material, no tail instances), places and scales each fish as `ComputeArtTransform` does at its own size share, writes each fish's tone, phase and swing and the last frame's (kept when a frame draws twice), stills a dead fish, and draws a species whose mesh cannot be loaded as the placeholder, saying so once.
- `Aquaria.Art.EquipmentMeshes` (M41) checks each equipment mesh against its record: made for its part, in the upright shape, for the equipment's material; the set-up above; the generator's triangles, a shade for every vertex; every vertex inside the cylinder (0.25 cm allowed); grey shades (R = G = B) that vary by at least 0.1; the geometry hash; and that nothing is made or imported that no part draws. `Aquaria.Art.SettingMaterials` checks that `M_AquariaEquipment` multiplies the look by the vertex colour raised to 2.2. `Aquaria.World.TankSetting` checks that each part is drawn with its mesh (where it has one), the others with the cylinders, each in its look.
- `Aquaria.World.ScapeArt` checks that the tank draws the art, and that a plant's markers are its shape. `Aquaria.Scape.MeshVariant` pins the variant choice. `Aquaria.World.WaterEffects` checks that reduced motion sets the world's Sway to 0, and turned off, back to 1.
- `Package.ps1` and `ReleaseCheck.ps1` check that every mesh in `Art/Export` is in the package.

**Made so far**

| Mesh | Item | Shape | Vertices | Triangles |
|---|---|---|---|---|
| `SM_Rock_River_01`–`03` | river stone | rounded | 2,562 | 5,120 |
| `SM_Rock_Lava_01`–`03` | lava rock | rounded | 10,242 | 20,480 |
| `SM_Rock_Slate_01`, `02` | slate slab | block | 6,146 | 12,288 |
| `SM_Driftwood_Branch_01` | branch driftwood | lying | 4,605 | 9,152 |
| `SM_Driftwood_Branch_02` | branch driftwood | lying | 4,364 | 8,688 |
| `SM_Plant_Vallisneria_01`, `02` | Vallisneria | upright | 1,168; 949 | 1,504; 1,222 |
| `SM_Plant_AmazonSword_01`, `02` | Amazon sword | upright | 1,515; 1,212 | 2,340; 1,872 |
| `SM_Plant_JavaFern_01`, `02` | Java fern | cone | 1,175; 1,013 | 1,852; 1,604 |
| `SM_Plant_Carpet_01`, `02` | dwarf carpet | block | 14,220; 13,212 | 7,110; 6,606 |
| `SM_Fish_NeonTetra` | neon tetra | fish | 1,617 | 3,044 |
| `SM_Fish_BronzeCorydoras` | bronze corydoras | fish | 1,605 | 3,010 |
| `SM_Fish_PearlGourami` | pearl gourami | fish | 1,981 | 3,764 |
| `SM_Fish_HarlequinRasbora` | harlequin rasbora | fish | 2,341 | 4,504 |
| `SM_Fish_Otocinclus` | otocinclus | fish | 1,555 | 2,950 |
| `SM_Fish_Kribensis` | kribensis | fish | 1,647 | 3,100 |
| `SM_EQ_CanisterBody` | canister filter | upright | 1,730 | 3,456 |
| `SM_EQ_CanisterHead` | canister filter | upright | 578 | 1,152 |
| `SM_EQ_Strainer` | canister and hang-on-back filters | upright | 2,178 | 4,352 |
| `SM_EQ_InternalBody` | internal filter | upright | 1,628 | 3,248 |
| `SM_EQ_Sponge` | sponge filter | upright | 2,162 | 4,320 |
| `SM_EQ_HangOnBox` | hang-on-back filter | upright, laid | 1,329 | 2,636 |
| `SM_EQ_HeaterTube` | heater | upright | 1,430 | 2,856 |
| `SM_EQ_HeaterHead` | heater | upright | 434 | 864 |
| `SM_EQ_LightBar` | light | upright, laid | 2,118 | 4,224 |
| `SM_EQ_AirPumpBody` | air pump | upright, laid | 1,087 | 2,108 |
| `SM_EQ_AirStone` | air pump | upright, laid | 1,171 | 2,324 |
| `SM_EQ_FeederDrum` | automatic feeder | upright, laid | 1,684 | 3,360 |

- River stones: squashed lumps with mottling, mineral flecks and, on one, a quartz vein.
- Lava rocks: cut by a few flat planes, then cragged and pitted, rust-patched and very rough.
- Slate slabs: stacked layers with ragged edges and a terraced top.
- Driftwood: a wandering, tapering branch with grooves, knots, a broken end and short side branches.
- Vallisneria: 16 and 13 long ribbon leaves from one crown, twisting and arching outward, paler toward their tips.
- Amazon sword: a rosette of 15 and 12 broad leaves on stalks, young and pale at the heart, darker and older outside, each with a pale midrib.
- Java fern: a brown, creeping rhizome with 13 and 11 dark, wavy fronds.
- Dwarf carpet: a low mat of tiny plantlets, three to five leaves each. The patch has a rounded, ragged outline, thinning toward it, with a few runners past it, so it reads as grown rather than as a square tile.
- Neon tetra: slim, with an electric-blue line from the eye to the adipose fin above a red rear belly, a silver front belly and clear fins.
- Bronze corydoras: deep and short, with a flat belly, bony plates down its flanks, a greenish sheen, barbels and a spotted tail.
- Pearl gourami: tall and flat, its silver body covered in pearly spots, a dark wandering line along its side, an orange throat, long, thread-like pelvic fins and a long anal fin.
- Harlequin rasbora: copper-pink, with a black wedge from below its back fin to the tail's stalk, and red-edged fins.
- Otocinclus: a small, low fish with a flat belly, mottled brown above a cream belly, with a dark stripe from the snout to a spot on the tail.
- Kribensis: a dwarf cichlid with a dark band along its side, a cherry-red belly, a long, gold-edged back fin with two eye-spots, and a rounded, spotted tail.
- Canister: a foot, a ribbed body and two clip bands under a pump head that rises to a priming button, with a seam.
- Intake strainer: a slotted cage with a closed, rounded foot.
- Internal filter: a rounded box with intake slots below and the motor's housing above, and the outlet's housing on its front, where the nozzle leaves.
- Sponge filter: a sponge of deep rings with a porous surface, under a plastic cap.
- Hang-on-back: a box taller than deep, with a lid along its top and a vent stripe on the lid, a rail along its glass side resting against the back glass, and the intake tube's socket on the lid.
- Heater: a glass tube with a rounded foot, the element's coil showing through as a darker spiral and a rubber collar, under a thermostat head with a chamfered top and a knurled dial.
- Light: a slim bar, darker along its top and at its end caps, with the LEDs' diffuser beneath and a dark bracket under each end, down to the rim.
- Air pump: a rounded body on four short feet that stand on the shelf, with a vent across its top and its outlet in the middle of its back, where the airline comes in.
- Air stone: a porous cylinder with rounded ends and the airline's connector at one end.
- Feeder: the motor's housing with a dial at one end, and the ribbed food drum beside it with its opening underneath.

**The tank's setting (M40)**
The setting is made in code and in `Scripts/Editor/BuildEffects.py`, not in Blender: there is no mesh to model. Each part has a material in `/Game/Aquaria/Effects`, and the tank actor keeps the placeholder look for any part whose material is missing (`TECHNICAL_ARCHITECTURE.md` §11, *The look on screen*).
- The sand (`M_AquariaSubstrate`): a 512 × 512 tile, 20 cm across, made at start from a seed (`AquariaSand::MakeTile`): fine, warm sand with lighter and darker grains and a slight mottle, strewn with small pebbles of six shades (beige, grey, brown, dark, rust and quartz), each rounded, with a darker rim and a shadowed gap round it. It carries colour, roughness (the sand matte, the pebbles a little glossier) and normals, so the grains catch the light. It reflects 24% of the light, where the placeholder's flat colour reflected 53%, and its pebbles cover 13% of it (measured by `Aquaria.Effects.Sand`): the lit sand no longer washes out. It is laid in world space, from above and along each side, so it never stretches. Its sides, seen through the glass, glow with the tank's light in the sand's own colour (M42), brightest at the top and fading downward, so they read as the sand behind the glass rather than as a dark band. They are dark at night.
- The backdrop (`M_AquariaBackdrop`) on the back glass: deep blue, glowing softly while the light is on, most just above the sand and fading upward and to the sides. The fish stand out against a gradient rather than a flat wall, and the plants' shadows fall on it. An algae film on the glass turns it greener and dims its glow.
- The equipment (`M_AquariaEquipment`): each part in its own colour and finish (`Tank/AquariaEquipmentLook.h`): a model's body in its `BodyColor`; hoses glossy dark green-grey; cables black; an airline pale silicone; an air stone grey and porous; a heater's tube glossy as glass; a light bar satin metal; a sponge filter's sponge matte and its lift tube clear. Kept dark and quiet, so the equipment stays secondary to the aquarium. Since M41 the bodies are modelled (*The equipment*, above), shaded by their meshes' vertex colours.
- The bubbles (`M_AquariaBubble`): a bright rim, a highlight and a faint core, brighter with the tank's light and glinting faintly at night.
- A fill light along the inside top of the front glass, half as bright as the tank's light and in its colour, without shadows. It stands in for the light the sand, glass and water bounce about, which this renderer does not work out: without it, the side of a fish or stone that faces the viewer faced away from all light (M39's gouramis were nearly black). With it the gouramis' pearl spots and orange throats show.
- The room round the aquarium (after 1.1.0): a soft, warm room light in front of the aquarium and above, a warm grey wall behind it and a wood floor under it. The stand, the frame, the equipment and the room now show, and the aquarium is still seen while its light is off. `TECHNICAL_ARCHITECTURE.md`, *The look on screen*, has the values.
- The exposure meters on the brighter half of the picture and no longer goes below EV100 6, so the dark room round the aquarium does not brighten the lit sand to white.
- To see the bubbles in a capture, run `Scripts\Capture.ps1 -Air`: the air pumps run throughout (the starter's rests while its light is on).
- Measured on screen (Epic, this machine, front view at 1920 × 1080; M40's captures in `Saved/Capture/m40-*`): the sand's top 203 of 255 (229 before), its grain and pebbles visible; the backdrop's blue 74 at the top and 108 halfway down.

**Known issues**
- A fish's fins are a little smaller than a real fish's, as they keep within the bounds its placeholder was drawn in (above).
- Every fish of a species has the same markings and proportions. Since M43 each differs a little in size (never above its species' adult length) and tone; a small fish keeps the clearances of a full-sized one, so it turns a little further from the glass and stones than it needs to.
- The equipment's hoses, pipes, cables, airline, clamps and the light's arms are cylinders (M41 modelled the bodies). A part's mesh keeps within its cylinder, so a boxy body (the internal filter, the hang-on-back, the light bar, the air pump) is narrower than the round part the layout gives it: the internal filter's back stands 1.5 cm off the back glass (its suction cups are not modelled), and the hang-on-back's box 2.4 cm off it, touching it by its rail. The canister's body and the heater are round, as they are in life.
- The fill light has no shadows, so it also lights, a little, what stands just behind the back glass and the equipment in the stand's cabinet. The cabinet itself is kept out of the tank's lights (M42).
- The room (after 1.1.0) is only a back wall and a floor, each plain: there are no side walls or ceiling. From the sides and from above, the dark sky shows past them. Only the viewed aquarium's room light is on, so a neighbour seen from the side is lit only by that light's edge.
- The driftwood's side branches are short, because the item is 6 cm thick and the branches stay inside its cylinder.
- The editor's preview of a tank's starting aquascape and equipment still draws the placeholder shapes; game worlds draw the art.
- Turning reduced motion off restarts the plants' sway where its wave is at that moment: they move up to about 1.8 cm in one frame.
- The glass limit is set for an item's smallest scale and the nearest place to the glass, so a Vallisneria or a sword sways less than it could at a larger scale or in the middle of the tank.
