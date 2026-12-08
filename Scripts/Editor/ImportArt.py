"""Import AQUARIA's art (M37): the meshes Scripts/Art/Blender made, and the materials they draw with.
Safe to run repeatedly.

- /Game/Aquaria/Art/Materials/M_AquariaScape: opaque and lit, its colour the mesh's vertex colour
  and its roughness the vertex alpha mapped to 0.25..0.95 (aquaria_art.py's ROUGHNESS_MIN/MAX).
  Used with instanced static meshes (the tank draws its items so). The vertex colour reaches the
  shader as the FBX's bytes: Blender writes them sRGB-encoded (fine steps in dark colours),
  Interchange keeps them (its FBX parser reads them as sRGB, the mesh build writes them back as
  sRGB) and the vertex factory does not decode them, so the material does (a power of 2.2).
- /Game/Aquaria/Art/Materials/M_AquariaPlant (M38): the same colour and roughness, drawn from both
  sides (leaves are single sheets), and swaying: each vertex moves by its share of the sway (its
  "Sway" UV channel, aquaria_art.py) in a slow current that travels across the tank (a sine of the
  time and the world position, PLANT_SWAY_*), times MPC_AquariaMotion's Sway.
- /Game/Aquaria/Art/Materials/MPC_AquariaMotion: one value, Sway (1). The game sets it to 0 under
  reduced motion (UAquariaWaterEffectsComponent), which stops every plant at its rest shape. It
  carries a token (made with it) that the plant material records, so a collection made again
  rebuilds the material that reads it.
- A plant mesh's record says how far a vertex of sway 1 may move (sway_reach_cm): the generator
  kept its leaves that far from the glass (aquaria_art.SWAY_REACH_CM). The material must not move
  them further: the import stops if PLANT_SWAY_CM x |(1, PLANT_SWAY_SIDE)| is above it.
- /Game/Aquaria/Art/Materials/M_AquariaFish (M39): the same colour and roughness, drawn from both
  sides (fins are single sheets), and bent sideways in a wave from the snout to the tail: a vertex
  at u along the fish (its "Bend" UV channel, U = 0.5 - x) moves ArtMeshLengthCm x swing x
  (BendHead + BendTail u^2) x sin(phase - BendWave u) along the mesh's Y, turned into the world by
  the instance's transform (which scales it with the fish). phase and swing are the instance's
  custom data 0 and 1; for the previous frame (motion vectors), 2 and 3. BendHead, BendTail and
  BendWave are scalar parameters holding AquariaFishBodyPlan's ArtBend* (FISH_BEND); the game sets
  no parameter, the test reads them. Its colour is multiplied by the instance's custom data 4, the
  fish's own tone (M43, AquariaFishBodyPlan::GetIndividualTone; 1 by default).
- A fish mesh's record holds the bend it was checked against the swim's bounds with (bend_head,
  bend_tail, bend_wave): the import stops unless it is the material's. Its bounds are extended
  sideways by the furthest its tail bends at its species' swing, so a bent tail is not culled.
- Art/Export/<Kind>/<name>.fbx -> /Game/Aquaria/Art/<Kind>/<name> (static mesh) for each kind
  (Scape, Fish, Equipment), drawn with the material its record names ("material": "scape", the
  default, "plant", "fish" or "equipment"). The equipment's meshes (M41, MakeEquipment.py) draw
  with /Game/Aquaria/Effects/M_AquariaEquipment, which Scripts/Editor/BuildEffects.py builds: run
  that first. The game finds them by name (AquariaEquipmentArt). Data/scape_items.json names the scape meshes (an item's "meshes") and
  Data/species.json the fish (a species' visual "mesh"); run this before
  Scripts/Editor/ImportContent.py.

Every mesh is set up the same way: no Nanite (the engine's basic shapes it replaces had none, and
this machine's D3D11 renderer has none), no collision (the game measures items from their shapes),
the file's normals (Blender's hard rims, not recomputed), its vertex colours, one material. The
import asks Interchange for these, but this engine applied its own project defaults over a task's
pipeline (Nanite came out on, and a convex collision hull was made), so they are set on the asset
after the import and checked. Its bounds must lie in its shape's 100 cm unit box. A mesh whose
source geometry is unchanged (the hash in its .json, kept in the asset's metadata) and which is set
up as above is left as it is, so a second run changes no file. A mesh is reimported when its
geometry changed or its set-up is wrong.

Like BuildEffects.py, the material's shaders compile only with a graphics device: run with -Render
(offscreen), which checks it compiles; without it the script says so with a warning.
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Render -Script Scripts/Editor/ImportArt.py
The log ends with "[AQUARIA] ImportArt OK" or "[AQUARIA] ImportArt FAILED".
"""

import hashlib
import json
import math
import os
import uuid

import unreal

ART_PATH = "/Game/Aquaria/Art"
MATERIALS_PATH = f"{ART_PATH}/Materials"
SCAPE_MATERIAL = "M_AquariaScape"
PLANT_MATERIAL = "M_AquariaPlant"
MOTION_COLLECTION = "MPC_AquariaMotion"
SWAY_PARAMETER = "Sway"
# Export folders under Art/Export, imported into /Game/Aquaria/Art/<folder>.
FISH_MATERIAL = "M_AquariaFish"

KINDS = ["Scape", "Fish", "Equipment"]
# A record's "material" -> the material its mesh draws with.
# The equipment's material is built by BuildEffects.py (its look comes from each part's instance).
EQUIPMENT_MATERIAL = "M_AquariaEquipment"
EQUIPMENT_MATERIAL_PATH = "/Game/Aquaria/Effects/M_AquariaEquipment"
RECORD_MATERIALS = {"scape": SCAPE_MATERIAL, "plant": PLANT_MATERIAL, "fish": FISH_MATERIAL, "equipment": EQUIPMENT_MATERIAL}
# The plants' current: how far a vertex of sway 1 moves (cm), how fast (radians per second), and
# how the wave travels across the tank (radians per cm of world X and Y). A second, smaller sine
# across it keeps the motion from looking like a metronome.
PLANT_SWAY_CM = 1.6
PLANT_SWAY_SPEED = 1.1
PLANT_SWAY_WAVE = (0.045, 0.03)
# The second sine, across the first: this share of its size, this much quicker, this far behind.
PLANT_SWAY_SIDE = 0.5
PLANT_SWAY_SIDE_SPEED = 1.7
PLANT_SWAY_SIDE_PHASE = 1.3
# How far a vertex of sway 1 can move, cm (both sines at their peaks).
PLANT_SWAY_REACH_CM = PLANT_SWAY_CM * math.hypot(1.0, PLANT_SWAY_SIDE)
# The token MPC_AquariaMotion is made with, in its metadata.
MOTION_TOKEN_TAG = "AquariaMotionToken"
GEOMETRY_TAG = "AquariaGeometry"
# The unit box's half size, cm, and the slack allowed: the generators let a vertex lie 0.2 cm
# outside its envelope (aquaria_art.py's ENVELOPE_TOLERANCE), and the FBX round trip rounds. The
# art test (Aquaria.Art.ScapeMeshes) allows the same.
UNIT_HALF_CM = 50.0
BOUNDS_SLACK_CM = 0.25
# aquaria_art.py: vertex alpha 0..1 is roughness ROUGHNESS_MIN..ROUGHNESS_MAX.
# The fish's bend (M39): AquariaFishBodyPlan's ArtBendHeadShare, ArtBendTailShare, ArtBendWaveRad
# (as the material's scalar parameters of these names), ArtMeshLengthCm and ArtCustomData*.
FISH_BEND = {"BendHead": 0.04, "BendTail": 0.26, "BendWave": 2.4}
FISH_RECORD_BEND = {"BendHead": "bend_head", "BendTail": "bend_tail", "BendWave": "bend_wave"}
FISH_MESH_LENGTH_CM = 100.0
FISH_CUSTOM_DATA = {"phase": 0, "swing": 1, "previous_phase": 2, "previous_swing": 3, "tone": 4}
# A fish mesh's bounds reach this much further sideways than its bend needs (cm in the mesh).
FISH_BOUNDS_SLACK_CM = 0.5

ROUGHNESS_MIN = 0.25
ROUGHNESS_MAX = 0.95
MAX_TRIANGLES = 25000
# Each material's graph version, kept in its metadata: a material of another version is rebuilt in
# place (so the meshes that use it keep it). A version is a number raised by hand when a graph's
# wiring below changes, followed by a hash of the constants the graph is built from (graph_version),
# so a changed constant rebuilds the material by itself. The plant material's includes the scape
# graph's (it is built on it) and the motion collection's token.
GRAPH_TAG = "AquariaGraphVersion"
GRAPH_WIRING = {SCAPE_MATERIAL: 2, PLANT_MATERIAL: 1, FISH_MATERIAL: 2}
# How many expressions the build made, in the material's metadata: a material holding others (nodes
# left behind, or added by hand) is rebuilt. This engine's delete_all_material_expressions removes
# only about half of a graph's nodes per call (found in M38: each rebuild had left orphans).
EXPRESSIONS_TAG = "AquariaExpressionCount"
MAX_DELETE_PASSES = 32
SRGB_DECODE_EXPONENT = 2.2

MEL = unreal.MaterialEditingLibrary
RENDERING = "-nullrhi" not in unreal.SystemLibrary.get_command_line().lower()


class ArtError(RuntimeError):
    pass


def project_file(*parts):
    return os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), *parts))


# --- Materials -------------------------------------------------------------------------------

# The expressions made since the last delete_all_expressions (expression() counts them).
made_expressions = [0]


def expression(material, cls, x, y, **properties):
    node = MEL.create_material_expression(material, cls, x, y)
    for name, value in properties.items():
        node.set_editor_property(name, value)
    made_expressions[0] += 1
    return node


def delete_all_expressions(material):
    """Every expression of the material, gone: delete_all_material_expressions is called until none
    is left (see EXPRESSIONS_TAG)."""
    for _ in range(MAX_DELETE_PASSES):
        if MEL.get_num_material_expressions(material) == 0:
            break
        MEL.delete_all_material_expressions(material)
    left = MEL.get_num_material_expressions(material)
    if left:
        raise ArtError(f"{material.get_path_name()} still has {left} expressions after {MAX_DELETE_PASSES} deletions.")
    made_expressions[0] = 0


def compile_errors(material):
    if not RENDERING:
        return []
    return [str(error) for error in MEL.recompile_material(material) or []]


def graph_version(name, motion_token=""):
    """The version a material's graph is built at (see GRAPH_TAG)."""
    constants = [SRGB_DECODE_EXPONENT, ROUGHNESS_MIN, ROUGHNESS_MAX]
    wiring = [GRAPH_WIRING[SCAPE_MATERIAL]]
    if name == PLANT_MATERIAL:
        constants += [PLANT_SWAY_CM, PLANT_SWAY_SPEED, *PLANT_SWAY_WAVE, PLANT_SWAY_SIDE, PLANT_SWAY_SIDE_SPEED, PLANT_SWAY_SIDE_PHASE, SWAY_PARAMETER, motion_token]
        wiring.append(GRAPH_WIRING[PLANT_MATERIAL])
    if name == FISH_MATERIAL:
        constants += [sorted(FISH_BEND.items()), FISH_MESH_LENGTH_CM, sorted(FISH_CUSTOM_DATA.items())]
        wiring.append(GRAPH_WIRING[FISH_MATERIAL])
    digest = hashlib.sha256(repr(constants).encode("utf-8")).hexdigest()[:12]
    return f"{'.'.join(str(number) for number in wiring)}-{digest}"


def scape_problems(material, version):
    problems = []
    if unreal.EditorAssetLibrary.get_metadata_tag(material, GRAPH_TAG) != version:
        problems.append(f"its graph is not version {version}")
    count = MEL.get_num_material_expressions(material)
    if unreal.EditorAssetLibrary.get_metadata_tag(material, EXPRESSIONS_TAG) != str(count):
        problems.append(f"it has {count} expressions, not the {unreal.EditorAssetLibrary.get_metadata_tag(material, EXPRESSIONS_TAG) or '(unrecorded)'} its build made")
    if material.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_OPAQUE:
        problems.append("its blend mode is not Opaque")
    if material.get_editor_property("shading_model") != unreal.MaterialShadingModel.MSM_DEFAULT_LIT:
        problems.append("its shading model is not Default Lit")
    if not material.get_editor_property("used_with_instanced_static_meshes"):
        problems.append("it is not marked for instanced static meshes")
    for prop, what in ((unreal.MaterialProperty.MP_BASE_COLOR, "Base Color"), (unreal.MaterialProperty.MP_ROUGHNESS, "Roughness")):
        if MEL.get_material_property_input_node(material, prop) is None:
            problems.append(f"nothing drives its {what}")
    return problems


def plant_problems(material, version):
    problems = scape_problems(material, version)
    if not material.get_editor_property("two_sided"):
        problems.append("it is not two-sided")
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET) is None:
        problems.append("nothing drives its World Position Offset (the sway)")
    return problems


def fish_problems(material, version):
    problems = scape_problems(material, version)
    if not material.get_editor_property("two_sided"):
        problems.append("it is not two-sided")
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET) is None:
        problems.append("nothing drives its World Position Offset (the bend)")
    colour = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
    if colour is None or colour.get_class().get_name() != "MaterialExpressionMultiply":
        problems.append("its colour is not multiplied by the fish's tone (M43)")
    names = [str(name) for name in MEL.get_scalar_parameter_names(material)]
    for name, value in FISH_BEND.items():
        if name not in names:
            problems.append(f"it has no scalar parameter {name}")
        elif abs(MEL.get_material_default_scalar_parameter_value(material, name) - value) > 1e-6:
            problems.append(f"its {name} is {MEL.get_material_default_scalar_parameter_value(material, name)}, not {value}")
    return problems


def build_fish_graph(material):
    build_scape_graph(material)
    material.set_editor_property("two_sided", True)
    # The bend (AquariaFishBodyPlan::GetArtBendFraction, in the mesh's centimetres):
    # (0, FISH_MESH_LENGTH_CM x swing x (BendHead + BendTail u^2) x sin(phase - BendWave u), 0) in the
    # instance's space, u = UV1.x; phase and swing from the instance's custom data (last frame's
    # when the renderer works out the previous frame's position, for motion vectors).
    def link(source, output, target, input_name):
        # The editing library names an expression's only input "" (it shortens "Input" to nothing).
        if not MEL.connect_material_expressions(source, output, target, input_name):
            raise ArtError(f"could not connect {source.get_name()} to {target.get_name()}'s input {input_name!r}.")

    def custom_data(key, x, y):
        return expression(material, unreal.MaterialExpressionPerInstanceCustomData, x, y,
                          data_index=FISH_CUSTOM_DATA[key], const_default_value=0.0)

    def this_or_last_frame(key, x, y):
        switch = expression(material, unreal.MaterialExpressionPreviousFrameSwitch, x + 200, y)
        link(custom_data(key, x, y), "", switch, "Current Frame")
        link(custom_data("previous_" + key, x, y + 100), "", switch, "Previous Frame")
        return switch

    def parameter(name, x, y):
        return expression(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=FISH_BEND[name])

    def combine(cls, a, b, x, y):
        node = expression(material, cls, x, y)
        link(a, "", node, "A")
        link(b, "", node, "B")
        return node

    phase = this_or_last_frame("phase", -1600, 400)
    swing = this_or_last_frame("swing", -1600, 650)
    bend_uv = expression(material, unreal.MaterialExpressionTextureCoordinate, -1600, 900, coordinate_index=1)
    u = expression(material, unreal.MaterialExpressionComponentMask, -1400, 900, r=True, g=False, b=False, a=False)
    link(bend_uv, "", u, "")
    u_squared = combine(unreal.MaterialExpressionMultiply, u, u, -1200, 950)
    envelope = combine(unreal.MaterialExpressionAdd, parameter("BendHead", -1200, 1100),
                       combine(unreal.MaterialExpressionMultiply, parameter("BendTail", -1200, 1200), u_squared, -1000, 1150), -800, 1100)
    lag = combine(unreal.MaterialExpressionMultiply, parameter("BendWave", -1200, 800), u, -1000, 800)
    wave = combine(unreal.MaterialExpressionSubtract, phase, lag, -800, 500)
    sine = expression(material, unreal.MaterialExpressionSine, -650, 500, period=6.283185307)
    link(wave, "", sine, "")
    reach = expression(material, unreal.MaterialExpressionMultiply, -1200, 650, const_b=FISH_MESH_LENGTH_CM)
    link(swing, "", reach, "A")
    side = combine(unreal.MaterialExpressionMultiply, combine(unreal.MaterialExpressionMultiply, reach, envelope, -600, 800), sine, -450, 600)
    zero = expression(material, unreal.MaterialExpressionConstant, -450, 750, r=0.0)
    across = combine(unreal.MaterialExpressionAppendVector, zero, side, -300, 600)
    offset = combine(unreal.MaterialExpressionAppendVector, across, zero, -150, 600)
    world = expression(material, unreal.MaterialExpressionTransform, 0, 600,
                       transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                       transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(offset, "", world, "")
    MEL.connect_material_property(world, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    # Each fish in its own tone (M43): the colour times the instance's custom data 4 (1 if unset).
    colour = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
    if colour is None:
        raise ArtError("the fish material's colour is not connected (build_scape_graph).")
    tone = expression(material, unreal.MaterialExpressionPerInstanceCustomData, -100, 100,
                      data_index=FISH_CUSTOM_DATA["tone"], const_default_value=1.0)
    toned = combine(unreal.MaterialExpressionMultiply, colour, tone, 100, 0)
    MEL.connect_material_property(toned, "", unreal.MaterialProperty.MP_BASE_COLOR)


def fish_bounds_extension_cm(record):
    """How far a fish mesh's bounds reach past its geometry on each side (Y): the furthest its
    tail bends at its species' swing, with FISH_BOUNDS_SLACK_CM."""
    swing = math.sin(math.radians(min(max(float(record.get("tail_swing_deg", 90.0)), 0.0), 90.0)))
    return round(FISH_MESH_LENGTH_CM * swing * (FISH_BEND["BendHead"] + FISH_BEND["BendTail"]) + FISH_BOUNDS_SLACK_CM, 3)


def bounds_extension(record):
    side = fish_bounds_extension_cm(record) if record.get("material") == "fish" else 0.0
    return unreal.Vector(0.0, side, 0.0)


def build_plant_graph(material, collection):
    build_scape_graph(material)
    material.set_editor_property("two_sided", True)
    # The sway: weight (UV1.x) x Sway x PLANT_SWAY_CM x (sin(phase), SIDE sin(SIDE_SPEED phase +
    # SIDE_PHASE), 0), phase = PLANT_SWAY_SPEED x time + the world position's dot with PLANT_SWAY_WAVE.
    weight_uv = expression(material, unreal.MaterialExpressionTextureCoordinate, -1400, 400, coordinate_index=1)
    weight = expression(material, unreal.MaterialExpressionComponentMask, -1200, 400, r=True, g=False, b=False, a=False)
    MEL.connect_material_expressions(weight_uv, "", weight, "")
    time = expression(material, unreal.MaterialExpressionTime, -1400, 550)
    speed = expression(material, unreal.MaterialExpressionMultiply, -1200, 550, const_b=PLANT_SWAY_SPEED)
    MEL.connect_material_expressions(time, "", speed, "A")
    position = expression(material, unreal.MaterialExpressionWorldPosition, -1400, 700,
                          world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    across = expression(material, unreal.MaterialExpressionComponentMask, -1200, 700, r=True, g=True, b=False, a=False)
    MEL.connect_material_expressions(position, "", across, "")
    wave = expression(material, unreal.MaterialExpressionConstant2Vector, -1200, 850, r=PLANT_SWAY_WAVE[0], g=PLANT_SWAY_WAVE[1])
    travel = expression(material, unreal.MaterialExpressionDotProduct, -1000, 750)
    MEL.connect_material_expressions(across, "", travel, "A")
    MEL.connect_material_expressions(wave, "", travel, "B")
    phase = expression(material, unreal.MaterialExpressionAdd, -850, 600)
    MEL.connect_material_expressions(speed, "", phase, "A")
    MEL.connect_material_expressions(travel, "", phase, "B")
    main_sine = expression(material, unreal.MaterialExpressionSine, -700, 550, period=6.283185307)
    MEL.connect_material_expressions(phase, "", main_sine, "")
    quicker = expression(material, unreal.MaterialExpressionMultiply, -700, 700, const_b=PLANT_SWAY_SIDE_SPEED)
    MEL.connect_material_expressions(phase, "", quicker, "A")
    shifted = expression(material, unreal.MaterialExpressionAdd, -550, 700, const_b=PLANT_SWAY_SIDE_PHASE)
    MEL.connect_material_expressions(quicker, "", shifted, "A")
    side_sine = expression(material, unreal.MaterialExpressionSine, -400, 700, period=6.283185307)
    MEL.connect_material_expressions(shifted, "", side_sine, "")
    side = expression(material, unreal.MaterialExpressionMultiply, -250, 700, const_b=PLANT_SWAY_SIDE)
    MEL.connect_material_expressions(side_sine, "", side, "A")
    flat = expression(material, unreal.MaterialExpressionAppendVector, -250, 550)
    MEL.connect_material_expressions(main_sine, "", flat, "A")
    MEL.connect_material_expressions(side, "", flat, "B")
    zero = expression(material, unreal.MaterialExpressionConstant, -250, 850, r=0.0)
    direction = expression(material, unreal.MaterialExpressionAppendVector, -100, 600)
    MEL.connect_material_expressions(flat, "", direction, "A")
    MEL.connect_material_expressions(zero, "", direction, "B")
    sway = expression(material, unreal.MaterialExpressionCollectionParameter, -1200, 1000, collection=collection, parameter_name=SWAY_PARAMETER)
    reach = expression(material, unreal.MaterialExpressionMultiply, -1000, 950, const_b=PLANT_SWAY_CM)
    MEL.connect_material_expressions(sway, "", reach, "A")
    weighted = expression(material, unreal.MaterialExpressionMultiply, -850, 450)
    MEL.connect_material_expressions(weight, "", weighted, "A")
    MEL.connect_material_expressions(reach, "", weighted, "B")
    offset = expression(material, unreal.MaterialExpressionMultiply, 50, 550)
    MEL.connect_material_expressions(direction, "", offset, "A")
    MEL.connect_material_expressions(weighted, "", offset, "B")
    MEL.connect_material_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def build_motion_collection():
    """MPC_AquariaMotion with its one value, Sway (1), and its token; kept as it is when it already
    has them (its parameter's id is what the plant material refers to)."""
    path = f"{MATERIALS_PATH}/{MOTION_COLLECTION}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        collection = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(collection, unreal.MaterialParameterCollection):
            raise ArtError(f"{path} exists but is a {type(collection).__name__}, not a MaterialParameterCollection.")
        scalars = list(collection.get_editor_property("scalar_parameters"))
        sway = [p for p in scalars if str(p.get_editor_property("parameter_name")) == SWAY_PARAMETER]
        if len(sway) != 1 or sway[0].get_editor_property("default_value") != 1.0:
            raise ArtError(f"{path} has no {SWAY_PARAMETER} of 1: fix it by hand, or delete it to make it again (the plant material is rebuilt with it).")
        if not unreal.EditorAssetLibrary.get_metadata_tag(collection, MOTION_TOKEN_TAG):
            # Made before it had a token: given one now (the plant material is rebuilt with it).
            unreal.EditorAssetLibrary.set_metadata_tag(collection, MOTION_TOKEN_TAG, uuid.uuid4().hex)
            if not unreal.EditorAssetLibrary.save_loaded_asset(collection, False):
                raise ArtError(f"could not save {path}.")
            unreal.log(f"[AQUARIA] {path} given its token")
        else:
            unreal.log(f"[AQUARIA] {path} unchanged")
        return collection
    collection = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        MOTION_COLLECTION, MATERIALS_PATH, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    if collection is None:
        raise ArtError(f"could not create {path}.")
    parameter = unreal.CollectionScalarParameter()
    parameter.set_editor_property("parameter_name", SWAY_PARAMETER)
    parameter.set_editor_property("default_value", 1.0)
    collection.set_editor_property("scalar_parameters", [parameter])
    unreal.EditorAssetLibrary.set_metadata_tag(collection, MOTION_TOKEN_TAG, uuid.uuid4().hex)
    if not unreal.EditorAssetLibrary.save_loaded_asset(collection, False):
        raise ArtError(f"could not save {path}.")
    unreal.log(f"[AQUARIA] {path} made ({SWAY_PARAMETER} = 1)")
    return collection


def build_scape_graph(material):
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    MEL.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    colors = expression(material, unreal.MaterialExpressionVertexColor, -500, 0)
    linear = expression(material, unreal.MaterialExpressionPower, -250, 0, const_exponent=SRGB_DECODE_EXPONENT)
    MEL.connect_material_expressions(colors, "", linear, "Base")
    MEL.connect_material_property(linear, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = expression(material, unreal.MaterialExpressionLinearInterpolate, -250, 150,
                           const_a=ROUGHNESS_MIN, const_b=ROUGHNESS_MAX)
    MEL.connect_material_expressions(colors, "A", roughness, "Alpha")
    MEL.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)


def build_material(name, version, problems_with, build_graph):
    path = f"{MATERIALS_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(material, unreal.Material):
            raise ArtError(f"{path} exists but is a {type(material).__name__}, not a Material.")
        problems = problems_with(material, version)
        errors = [] if problems else compile_errors(material)
        if errors:
            problems.append(f"it does not compile: {'; '.join(errors)}")
        if not problems:
            unreal.log(f"[AQUARIA] {path} unchanged")
            return material
        unreal.log_warning(f"[AQUARIA] {path} is rebuilt in place: {'; '.join(problems)}.")
        delete_all_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIALS_PATH, unreal.Material, unreal.MaterialFactoryNew())
        if material is None:
            raise ArtError(f"could not create {path}.")
    made_expressions[0] = MEL.get_num_material_expressions(material)  # 0: a new or emptied material
    build_graph(material)
    if MEL.get_num_material_expressions(material) != made_expressions[0]:
        raise ArtError(f"{path} has {MEL.get_num_material_expressions(material)} expressions after its build made {made_expressions[0]}.")
    unreal.EditorAssetLibrary.set_metadata_tag(material, GRAPH_TAG, version)
    unreal.EditorAssetLibrary.set_metadata_tag(material, EXPRESSIONS_TAG, str(made_expressions[0]))
    MEL.layout_material_expressions(material)
    errors = [str(error) for error in MEL.recompile_material(material) or []] if RENDERING else []
    if not RENDERING:
        MEL.recompile_material(material)
    if errors:
        raise ArtError(f"{path} does not compile: {'; '.join(errors)}")
    problems = problems_with(material, version)
    if problems:
        raise ArtError(f"{path} was built wrong: {'; '.join(problems)}.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(material, False):
        raise ArtError(f"could not save {path}.")
    unreal.log(f"[AQUARIA] {path} built ({MEL.get_num_material_expressions(material)} expressions, graph version {version})")
    return material


# --- Meshes ----------------------------------------------------------------------------------

def import_pipeline():
    """The Interchange settings every AQUARIA mesh is imported with (see the docstring)."""
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    mesh = pipeline.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("import_static_meshes", True)
    mesh.set_editor_property("import_skeletal_meshes", False)
    mesh.set_editor_property("build_nanite", False)
    mesh.set_editor_property("collision", False)
    mesh.set_editor_property("generate_lightmap_u_vs", False)
    common = pipeline.get_editor_property("common_meshes_properties")
    common.set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    common.set_editor_property("recompute_normals", False)
    common.set_editor_property("recompute_tangents", True)
    common.set_editor_property("import_lods", False)
    materials = pipeline.get_editor_property("material_pipeline")
    materials.set_editor_property("import_materials", False)
    return pipeline


def mesh_editor():
    return unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def collision_count(mesh):
    """The mesh's collision shapes: the import makes a convex hull, which the simple count leaves out."""
    editor = mesh_editor()
    return editor.get_simple_collision_count(mesh) + editor.get_convex_collision_count(mesh)


def configure_mesh(mesh, material, record):
    """The set-up every AQUARIA mesh has (see the docstring), whatever the import made."""
    nanite = mesh.get_editor_property("nanite_settings")
    if nanite.get_editor_property("enabled"):
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
    editor = mesh_editor()
    settings = editor.get_lod_build_settings(mesh, 0)
    settings.set_editor_property("recompute_normals", False)
    settings.set_editor_property("recompute_tangents", True)
    settings.set_editor_property("generate_lightmap_u_vs", False)
    editor.set_lod_build_settings(mesh, 0, settings)
    if collision_count(mesh) > 0:
        editor.remove_collisions(mesh)  # every shape, the convex hull included
    mesh.set_material(0, material)
    extension = bounds_extension(record)
    mesh.set_editor_property("positive_bounds_extension", extension)
    mesh.set_editor_property("negative_bounds_extension", extension)


def mesh_problems(mesh, material, record):
    """What is wrong with an imported mesh, for its record (the generator's .json)."""
    problems = []
    if mesh.get_editor_property("nanite_settings").get_editor_property("enabled"):
        problems.append("Nanite is on")
    editor = mesh_editor()
    settings = editor.get_lod_build_settings(mesh, 0)
    if settings.get_editor_property("recompute_normals"):
        problems.append("its normals are recomputed, not the file's")
    if settings.get_editor_property("generate_lightmap_u_vs"):
        problems.append("it generates lightmap UVs")
    if collision_count(mesh) > 0:
        problems.append("it has collision")
    slots = mesh.get_editor_property("static_materials")
    if len(slots) != 1 or slots[0].get_editor_property("material_interface") != material:
        problems.append(f"its material is not {material.get_name()} alone")
    box = mesh.get_bounding_box()
    limit = UNIT_HALF_CM + BOUNDS_SLACK_CM
    reach = max(abs(box.min.x), abs(box.min.y), abs(box.min.z), abs(box.max.x), abs(box.max.y), abs(box.max.z))
    if reach > limit:
        problems.append(f"it reaches {reach:.2f} cm from its centre, outside its unit box")
    if mesh.get_num_lods() != 1:
        problems.append(f"it has {mesh.get_num_lods()} LODs, not 1")
    triangles = record.get("triangles", 0)
    if triangles > MAX_TRIANGLES:
        problems.append(f"it has {triangles} triangles, above {MAX_TRIANGLES}")
    channel = {"plant": "Sway", "fish": "Bend"}.get(record.get("material"))
    if channel and editor.get_num_uv_channels(mesh, 0) < 2:
        problems.append(f"it has no {channel} UV channel (UV 1)")
    extension = bounds_extension(record)
    for prop in ("positive_bounds_extension", "negative_bounds_extension"):
        found = mesh.get_editor_property(prop)
        if max(abs(found.x - extension.x), abs(found.y - extension.y), abs(found.z - extension.z)) > 1e-3:
            problems.append(f"its {prop} is ({found.x:g}, {found.y:g}, {found.z:g}), not ({extension.x:g}, {extension.y:g}, {extension.z:g})")
    return problems


def import_mesh(fbx_path, folder, name, material, record):
    path = f"{folder}/{name}"
    digest = record["geometry_sha256"]
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mesh = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            raise ArtError(f"{path} exists but is a {type(mesh).__name__}, not a StaticMesh.")
        if unreal.EditorAssetLibrary.get_metadata_tag(mesh, GEOMETRY_TAG) == digest and not mesh_problems(mesh, material, record):
            unreal.log(f"[AQUARIA] {path} unchanged")
            return "unchanged"
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False
    task.set_editor_property("options", import_pipeline())
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    # A failed reimport leaves the old mesh at the path: only a mesh this import made is taken, or
    # the old geometry would be stamped with the new hash.
    made = [str(made_path) for made_path in task.imported_object_paths]
    mesh = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not isinstance(mesh, unreal.StaticMesh) or not any(made_path.split(".")[0] == path for made_path in made):
        raise ArtError(f"importing {fbx_path} made no static mesh at {path} (made: {', '.join(made) or 'nothing'}; the log's Interchange lines say why).")
    configure_mesh(mesh, material, record)
    unreal.EditorAssetLibrary.set_metadata_tag(mesh, GEOMETRY_TAG, digest)
    problems = mesh_problems(mesh, material, record)
    if problems:
        raise ArtError(f"{path}: {'; '.join(problems)}.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise ArtError(f"could not save {path}.")
    box = mesh.get_bounding_box()
    unreal.log(f"[AQUARIA] {path} imported: {record.get('triangles')} triangles, bounds {box.min.x:.1f}..{box.max.x:.1f}, "
               f"{box.min.y:.1f}..{box.max.y:.1f}, {box.min.z:.1f}..{box.max.z:.1f} cm")
    return "imported"


def import_kind(kind, materials):
    source = project_file("Art", "Export", kind)
    folder = f"{ART_PATH}/{kind}"
    if not os.path.isdir(source):
        raise ArtError(f"{source} does not exist: run the Blender generators first (Scripts/RunBlender.ps1).")
    names = sorted(file[:-5] for file in os.listdir(source) if file.endswith(".json"))
    if not names:
        raise ArtError(f"{source} has no meshes.")
    counts = {"imported": 0, "unchanged": 0}
    for name in names:
        fbx_path = os.path.join(source, name + ".fbx")
        if not os.path.isfile(fbx_path):
            raise ArtError(f"{name}.json has no {name}.fbx beside it in {source}.")
        with open(os.path.join(source, name + ".json"), encoding="utf-8") as handle:
            record = json.load(handle)
        if record.get("name") != name or not record.get("geometry_sha256"):
            raise ArtError(f"{name}.json does not describe {name} (no name or geometry hash).")
        material_key = record.get("material", "scape")
        if material_key not in RECORD_MATERIALS:
            raise ArtError(f"{name}.json names material {material_key!r}; known: {', '.join(sorted(RECORD_MATERIALS))}.")
        if material_key == "plant" and record.get("sway_reach_cm", 0.0) < PLANT_SWAY_REACH_CM - 1e-6:
            raise ArtError(f"{name} was made for a sway of {record.get('sway_reach_cm', 0.0)} cm, and the plant material sways "
                           f"{PLANT_SWAY_REACH_CM:.3f} cm: its leaves could reach the glass. Raise aquaria_art.SWAY_REACH_CM and run "
                           f"Scripts/Art/Blender/MakePlants.py again, or lower PLANT_SWAY_*.")
        if material_key == "fish":
            made_for = {key: record.get(field) for key, field in FISH_RECORD_BEND.items()}
            if any(not isinstance(made_for[key], (int, float)) or abs(made_for[key] - value) > 1e-9 for key, value in FISH_BEND.items()):
                raise ArtError(f"{name} was checked against the swim's bounds for a bend of {made_for}, and the fish material bends "
                               f"{FISH_BEND}: make MakeFish.py's BEND_* and FISH_BEND here AquariaFishBodyPlan's ArtBend* and run "
                               f"Scripts/Art/Blender/MakeFish.py again.")
        counts[import_mesh(fbx_path, folder, name, materials[RECORD_MATERIALS[material_key]], record)] += 1
    # Meshes whose source is gone are reported, not deleted: the data may still name them.
    for path in unreal.EditorAssetLibrary.list_assets(folder, recursive=False, include_folder=False):
        asset_name = path.rsplit("/", 1)[-1].split(".")[0]
        if asset_name not in names:
            unreal.log_warning(f"[AQUARIA] {folder}/{asset_name} has no source in {source}; delete it if nothing names it.")
    return counts


try:
    if not RENDERING:
        unreal.log_warning("[AQUARIA] ImportArt: no graphics device (-nullrhi), so no shader was compiled; run with -Render to check the materials compile.")
    motion = build_motion_collection()
    motion_token = unreal.EditorAssetLibrary.get_metadata_tag(motion, MOTION_TOKEN_TAG)
    materials = {
        SCAPE_MATERIAL: build_material(SCAPE_MATERIAL, graph_version(SCAPE_MATERIAL), scape_problems, build_scape_graph),
        PLANT_MATERIAL: build_material(PLANT_MATERIAL, graph_version(PLANT_MATERIAL, motion_token), plant_problems,
                                       lambda material: build_plant_graph(material, motion)),
        FISH_MATERIAL: build_material(FISH_MATERIAL, graph_version(FISH_MATERIAL), fish_problems, build_fish_graph),
    }
    equipment = unreal.EditorAssetLibrary.load_asset(EQUIPMENT_MATERIAL_PATH) if unreal.EditorAssetLibrary.does_asset_exist(EQUIPMENT_MATERIAL_PATH) else None
    if not isinstance(equipment, unreal.Material):
        raise ArtError(f"{EQUIPMENT_MATERIAL_PATH} is not built: run Scripts/Editor/BuildEffects.py (with -Render) first.")
    materials[EQUIPMENT_MATERIAL] = equipment
    summary = []
    for kind in KINDS:
        counts = import_kind(kind, materials)
        summary.append(f"{kind}: {counts['imported']} imported, {counts['unchanged']} unchanged")
    unreal.log(f"[AQUARIA] ImportArt OK ({'; '.join(summary)})")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] ImportArt FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
