"""Build AQUARIA's effect and setting materials (M27, M28, M40). Safe to run repeatedly.

- /Game/Aquaria/Effects/M_AquariaCaustics: the light's ripples on an aquarium's bottom, a deferred
  decal material (translucent) that adds light (emissive only, M28): the ripples brighten what they
  fall on rather than tinting it, and fade on faces that do not look up, where light from above would
  streak. The face's normal is the scene's (the WorldNormal scene texture, which a deferred decal may
  read, M40); M28 found it from how the position changed across the screen, which broke into bright
  dots along every outline, and folded faces looking down in with those looking up. The pattern is
  made in code at run time (AquariaCaustics::MakePattern) and set on the material's Pattern texture
  parameter; the game ships no texture for it.
  Parameters (UAquariaWaterEffectsComponent sets them):
    Pattern  (texture)  the tileable pattern, sRGB
    Tiles    (vector)   how many times it repeats along the decal's U and V: U runs along the decal's Z,
                        which is the tank's depth (front to back), V along its Y, the tank's length
    Speed    (scalar)   how fast it drifts, tiles a second (0 stills it: reduced motion)
    Ways     (vector)   the ways the two copies drift, per tile of drift: RG the first, BA the second
                        (the component's CausticsFirstWay and CausticsSecondWay, set from C++)
    Offset   (vector)   where the drift has got to, tiles: RG the first copy's, BA the second's. The
                        drift is time x Speed x a copy's way + its offset; the component moves the
                        offset when it changes the speed, so the pattern carries on and never jumps.
    Strength (scalar)   how much of Brightness shows, 0..1 (0 hides it)
    Brightness (scalar) the light the ripples' brightest lines add at full Strength (scene
                        luminance, as the tank's light makes it; UAquariaWaterEffectsComponent sets it)
    Tint     (vector)   its colour
  Two copies of the pattern drift in different ways (Ways) at different scales; where they cross
  (their minimum) the curves are thin and shift, as ripples do.
- /Game/Aquaria/Effects/M_AquariaGlass (M28): an aquarium's side glass and its water's surface, lit
  translucent (Surface TranslucencyVolume: diffuse light from the translucency volume, and the scene's
  reflections, which the Fresnel opacity shows at a grazing angle; no lights' highlights, which per-pixel
  lighting would add at a higher cost). Parameters (the
  tank actor sets them):
    Color       (vector)  its tint (the algae film and the water's colour move it)
    Opacity     (scalar)  how much it hides, seen straight on
    EdgeOpacity (scalar)  how much it hides at a grazing angle (Fresnel), so the glass shows as glass
- /Game/Aquaria/Effects/M_AquariaSubstrate (M40): the sand, lit and opaque. Its colours (with the
  roughness in alpha) and normals are a tile made in code (AquariaSand::MakeTile: sand grains with
  scattered pebbles), laid on the box from above (top) or from the side (its sides, along the face) in
  world space, so it never stretches whatever the tank's size. Parameters (the tank actor sets them):
    Albedo (texture)  the tile's colours, sRGB, roughness in alpha
    Normal (texture)  its normals, linear, 0.5 + 0.5 x the normal
    TileCm (scalar)   how wide a tile is on the sand (AquariaSand::TileCm)
    SideGlow (scalar) how brightly its sides glow with the tank's light (M42: the light carried down
                      through the sand behind the glass; 0 in the dark)
- /Game/Aquaria/Effects/M_AquariaBackdrop (M40): the backdrop on the back glass, lit and opaque, in
  its colour, glowing while the tank's light is on (the light caught in it): brightest just above
  the sand, fading upward and toward its sides, so the fish stand out against a soft gradient rather
  than a flat wall. Parameters: Color (vector: the surface's colour, green as an algae film covers
  the glass), GlowColor (vector: the glow's colour, the clean backdrop's, dimmed by the film), Glow
  (scalar: the glow's brightness; 0 with the light off).
- /Game/Aquaria/Effects/M_AquariaBubble (M40): a rising bubble, additive and unlit: a bright rim
  (Fresnel), a highlight where it faces the camera and a faint core, so it shows as a bright, clear
  bead rather than a dark dot. Instanced. Parameters: Color (vector), Brightness (scalar; the tank
  actor raises it with the tank's light).
- /Game/Aquaria/Effects/M_AquariaEquipment (M40): the equipment's parts (filters, heaters, lights,
  air pumps, feeders), lit and opaque, each instance in its own look from its custom data: 0-2 the
  colour (linear), 3 the roughness, 4 the metallic (AquariaEquipmentLook::ToCustomData). The colour
  is shaded by the mesh's vertex colour (M41: the equipment's art, Scripts/Art/Blender/
  MakeEquipment.py, carries greys for its grooves, slots and dials), decoded from sRGB as
  ImportArt.py's art material decodes it; the engine cylinder has none, which reads as white and
  leaves its look as it was. No parameters.

An existing material with the right domain, blend mode, lighting and parameters, which compiles and
carries this script's version of its graph (the AquariaGraphVersion metadata tag: a hash of the
constants it is built with and of its build function's compiled code), is left as it is, so a second
run changes no file. One that differs, carries another version or does not compile is rebuilt:
changing a constant, a number in a graph or its wiring rebuilds the material; a comment does not.

The material's shaders are compiled only with a real graphics device: run with -Render (offscreen,
no window), which checks that it compiles. Without it (-nullrhi) nothing is compiled, and the
script says so with a warning.
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Render -Script Scripts/Editor/BuildEffects.py
The log ends with "[AQUARIA] BuildEffects OK" or "[AQUARIA] BuildEffects FAILED".
"""

import hashlib
import types

import unreal

EFFECTS_PATH = "/Game/Aquaria/Effects"
CAUSTICS_NAME = "M_AquariaCaustics"
GLASS_NAME = "M_AquariaGlass"
SUBSTRATE_NAME = "M_AquariaSubstrate"
BACKDROP_NAME = "M_AquariaBackdrop"
BUBBLE_NAME = "M_AquariaBubble"
EQUIPMENT_NAME = "M_AquariaEquipment"
SCALARS = {"Speed", "Strength", "Brightness"}
VECTORS = {"Tiles", "Tint", "Offset", "Ways"}
GLASS_SCALARS = {"Opacity", "EdgeOpacity"}
GLASS_VECTORS = {"Color"}
# Each material's graph version, kept in its metadata: one of another version (or none) is rebuilt.
# A version is a hash of the module constants its graph is built from and of its build function's
# compiled code (graph_version), so changing a graph, or a number in it, rebuilds it by itself.
GRAPH_TAG = "AquariaGraphVersion"
# The ripples show on a surface whose normal points up by more than this (z), fully from
# CAUSTICS_LEVEL_FROM + 1 / CAUSTICS_LEVEL_GAIN.
CAUSTICS_LEVEL_FROM = 0.35
CAUSTICS_LEVEL_GAIN = 2.0
# AquariaSand::TileCm, the substrate's TileCm parameter's default (the tank sets it).
SAND_TILE_CM = 20.0
# The sand's sides glow (M42) brightest at the top of the box, fading to this share at its bottom.
SAND_SIDE_GLOW_BOTTOM_SHARE = 0.35
# A linear engine texture holding a flat normal (0.5, 0.5, 1), the Normal parameter's default.
FLAT_NORMAL_TEXTURE = "/Engine/EngineMaterials/DefaultNormal_Uncompressed.DefaultNormal_Uncompressed"
# AquariaEquipmentLook::CustomDataCount: R, G, B, roughness, metallic.
EQUIPMENT_CUSTOM_DATA = 5
# The vertex colour reaches the shader as the FBX's sRGB bytes (ImportArt.py's SRGB_DECODE_EXPONENT).
SRGB_DECODE_EXPONENT = 2.2
# The backdrop's glow across it (local position, the unit cube's -50..50): brightest just above the
# sand, fading upward to BACKDROP_TOP_SHARE at the top and toward the sides by BACKDROP_SIDE_FADE.
BACKDROP_TOP_SHARE = 0.12
BACKDROP_SIDE_FADE = 0.4
# A bubble: how much its middle shows, its rim (Fresnel exponent) and its highlight's tightness.
BUBBLE_CORE = 0.12
BUBBLE_RIM_EXPONENT = 2.5
BUBBLE_HIGHLIGHT_EXPONENT = 40.0
# Ways' default, for the material's preview only: the game sets it from
# UAquariaWaterEffectsComponent::CausticsFirstWay and CausticsSecondWay.
DEFAULT_WAYS = unreal.LinearColor(0.8, 0.6, -0.6, 0.75)
TEXTURES = {"Pattern"}
# A default for the Pattern parameter: any sRGB engine texture, as the game's pattern is sRGB.
DEFAULT_TEXTURES = ("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture",
                    "/Engine/EngineMaterials/DefaultDiffuse.DefaultDiffuse")

MEL = unreal.MaterialEditingLibrary
# With -nullrhi no shader is compiled, so a material's errors are not found.
RENDERING = "-nullrhi" not in unreal.SystemLibrary.get_command_line().lower()


class BuildError(RuntimeError):
    pass


def names(values):
    return {str(value) for value in values}


def compile_errors(material):
    """The material's compile errors for this device's shader platform; none without one."""
    return [str(error) for error in MEL.recompile_material(material)] if RENDERING else []


def compiled(material):
    """What the compile gave, for the log."""
    if not RENDERING:
        return "not compiled (-nullrhi)"
    stats = MEL.get_statistics(material)
    return f"compiles: {stats.num_pixel_shader_instructions} pixel shader instructions, {stats.num_samplers} samplers"


def missing_parameters(material, scalars, vectors, textures):
    problems = []
    for kind, wanted, found in (("scalar", scalars, names(MEL.get_scalar_parameter_names(material))),
                                ("vector", vectors, names(MEL.get_vector_parameter_names(material))),
                                ("texture", textures, names(MEL.get_texture_parameter_names(material)))):
        missing = sorted(wanted - found)
        if missing:
            problems.append(f"it has no {kind} parameter {', '.join(missing)}")
    return problems


def code_fingerprint(code):
    """A function's compiled code: its instructions, the names it uses and its constants (nested
    functions' too), without its comments or line numbers. Editing a graph's wiring or a number in it
    changes it; editing a comment does not. The helpers a graph calls (expression, connect) are not
    in it: a change to them that changes what they build needs the materials deleted."""
    parts = [code.co_code.hex(), repr(code.co_names)]
    for const in code.co_consts:
        parts.append(code_fingerprint(const) if isinstance(const, types.CodeType) else repr(const))
    return "|".join(parts)


def graph_version(name):
    """The version a material's graph is built at (see GRAPH_TAG)."""
    ways = (DEFAULT_WAYS.r, DEFAULT_WAYS.g, DEFAULT_WAYS.b, DEFAULT_WAYS.a)
    constants = {
        CAUSTICS_NAME: [CAUSTICS_LEVEL_FROM, CAUSTICS_LEVEL_GAIN, sorted(SCALARS), sorted(VECTORS), sorted(TEXTURES), ways, DEFAULT_TEXTURES],
        GLASS_NAME: [sorted(GLASS_SCALARS), sorted(GLASS_VECTORS)],
        SUBSTRATE_NAME: [SAND_TILE_CM, FLAT_NORMAL_TEXTURE, SAND_SIDE_GLOW_BOTTOM_SHARE],
        BACKDROP_NAME: [BACKDROP_TOP_SHARE, BACKDROP_SIDE_FADE],
        BUBBLE_NAME: [BUBBLE_CORE, BUBBLE_RIM_EXPONENT, BUBBLE_HIGHLIGHT_EXPONENT],
        EQUIPMENT_NAME: [EQUIPMENT_CUSTOM_DATA, SRGB_DECODE_EXPONENT],
    }[name]
    code = code_fingerprint(GRAPH_BUILDERS[name].__code__)
    return hashlib.sha256(repr(constants).encode("utf-8") + code.encode("utf-8")).hexdigest()[:16]


def version_problems(material, name):
    found = unreal.EditorAssetLibrary.get_metadata_tag(material, GRAPH_TAG)
    return [] if found == graph_version(name) else [f"its graph is version {found or '(none)'}, not {graph_version(name)}"]


def surface_problems(material, blend, shading, instanced):
    problems = []
    if material.get_editor_property("material_domain") != unreal.MaterialDomain.MD_SURFACE:
        problems.append("its domain is not Surface")
    if material.get_editor_property("blend_mode") != blend:
        problems.append(f"its blend mode is not {blend}")
    if material.get_editor_property("shading_model") != shading:
        problems.append(f"its shading model is not {shading}")
    if instanced and not material.get_editor_property("used_with_instanced_static_meshes"):
        problems.append("it is not marked for instanced static meshes")
    return problems


def substrate_problems(material):
    problems = version_problems(material, SUBSTRATE_NAME) + surface_problems(
        material, unreal.BlendMode.BLEND_OPAQUE, unreal.MaterialShadingModel.MSM_DEFAULT_LIT, False)
    if material.get_editor_property("tangent_space_normal"):
        problems.append("its normal is in tangent space (it writes a world-space one)")
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR) is None:
        problems.append("its sides do not glow (nothing on Emissive Color)")
    return problems + missing_parameters(material, {"TileCm", "SideGlow"}, set(), {"Albedo", "Normal"})


def backdrop_problems(material):
    problems = version_problems(material, BACKDROP_NAME) + surface_problems(
        material, unreal.BlendMode.BLEND_OPAQUE, unreal.MaterialShadingModel.MSM_DEFAULT_LIT, False)
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR) is None:
        problems.append("it does not glow (nothing on Emissive Color)")
    return problems + missing_parameters(material, {"Glow"}, {"Color", "GlowColor"}, set())


def bubble_problems(material):
    problems = version_problems(material, BUBBLE_NAME) + surface_problems(
        material, unreal.BlendMode.BLEND_ADDITIVE, unreal.MaterialShadingModel.MSM_UNLIT, True)
    return problems + missing_parameters(material, {"Brightness"}, {"Color"}, set())


def equipment_problems(material):
    problems = version_problems(material, EQUIPMENT_NAME) + surface_problems(
        material, unreal.BlendMode.BLEND_OPAQUE, unreal.MaterialShadingModel.MSM_DEFAULT_LIT, True)
    for prop, what in ((unreal.MaterialProperty.MP_BASE_COLOR, "Base Color"), (unreal.MaterialProperty.MP_ROUGHNESS, "Roughness"),
                       (unreal.MaterialProperty.MP_METALLIC, "Metallic")):
        if MEL.get_material_property_input_node(material, prop) is None:
            problems.append(f"nothing drives its {what}")
    return problems


def caustics_problems(material):
    problems = version_problems(material, CAUSTICS_NAME)
    if material.get_editor_property("material_domain") != unreal.MaterialDomain.MD_DEFERRED_DECAL:
        problems.append("its domain is not Deferred Decal")
    if material.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_TRANSLUCENT:
        problems.append("its blend mode is not Translucent")
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR) is not None:
        problems.append("it writes a base colour (it only adds light)")
    if MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR) is None:
        problems.append("it adds no light (nothing on Emissive Color)")
    return problems + missing_parameters(material, SCALARS, VECTORS, TEXTURES)


def glass_problems(material):
    problems = version_problems(material, GLASS_NAME)
    if material.get_editor_property("material_domain") != unreal.MaterialDomain.MD_SURFACE:
        problems.append("its domain is not Surface")
    if material.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_TRANSLUCENT:
        problems.append("its blend mode is not Translucent")
    if material.get_editor_property("translucency_lighting_mode") != unreal.TranslucencyLightingMode.TLM_SURFACE:
        problems.append("its lighting is not Surface TranslucencyVolume")
    return problems + missing_parameters(material, GLASS_SCALARS, GLASS_VECTORS, set())


def default_texture():
    for path in DEFAULT_TEXTURES:
        texture = unreal.load_asset(path)
        if texture is not None and texture.get_editor_property("srgb"):
            return texture
    raise BuildError("no sRGB engine texture found for the Pattern parameter's default.")


def expression(material, cls, x, y, **properties):
    node = MEL.create_material_expression(material, cls, x, y)
    if node is None:
        raise BuildError(f"could not create a {cls.__name__}.")
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def connect(source, source_output, target, target_input):
    if not MEL.connect_material_expressions(source, source_output, target, target_input):
        raise BuildError(f"could not connect {type(source).__name__}.{source_output or 'out'} to {type(target).__name__}.{target_input or 'in'}.")


def connect_property(source, source_output, prop):
    if not MEL.connect_material_property(source, source_output, prop):
        raise BuildError(f"could not connect {type(source).__name__} to {prop}.")


def build_caustics_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    texture = default_texture()

    # UV = the decal's coordinates times the tiles.
    coords = expression(material, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    tiles = expression(material, unreal.MaterialExpressionVectorParameter, -1400, 150,
                       parameter_name="Tiles", default_value=unreal.LinearColor(8.0, 4.0, 0.0, 0.0))
    tiles_rg = expression(material, unreal.MaterialExpressionComponentMask, -1200, 150, r=True, g=True, b=False, a=False)
    connect(tiles, "", tiles_rg, "")
    uv = expression(material, unreal.MaterialExpressionMultiply, -1000, 50)
    connect(coords, "", uv, "A")
    connect(tiles_rg, "", uv, "B")

    # The drift: time times the speed, along two directions.
    time = expression(material, unreal.MaterialExpressionTime, -1400, 350)
    speed = expression(material, unreal.MaterialExpressionScalarParameter, -1400, 450, parameter_name="Speed", default_value=0.05)
    drift = expression(material, unreal.MaterialExpressionMultiply, -1200, 400)
    connect(time, "", drift, "A")
    connect(speed, "", drift, "B")
    ways = expression(material, unreal.MaterialExpressionVectorParameter, -1400, 600, parameter_name="Ways", default_value=DEFAULT_WAYS)
    first_way = expression(material, unreal.MaterialExpressionComponentMask, -1200, 550, r=True, g=True, b=False, a=False)
    connect(ways, "RGBA", first_way, "")
    second_way = expression(material, unreal.MaterialExpressionComponentMask, -1200, 650, r=False, g=False, b=True, a=True)
    connect(ways, "RGBA", second_way, "")
    first_shift = expression(material, unreal.MaterialExpressionMultiply, -1000, 450)
    connect(drift, "", first_shift, "A")
    connect(first_way, "", first_shift, "B")
    second_shift = expression(material, unreal.MaterialExpressionMultiply, -1000, 600)
    connect(drift, "", second_shift, "A")
    connect(second_way, "", second_shift, "B")
    # Plus where the drift had got to when the speed last changed.
    offset_parameter = expression(material, unreal.MaterialExpressionVectorParameter, -1200, 800,
                                  parameter_name="Offset", default_value=unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
    first_offset = expression(material, unreal.MaterialExpressionComponentMask, -1000, 750, r=True, g=True, b=False, a=False)
    connect(offset_parameter, "RGBA", first_offset, "")
    second_offset = expression(material, unreal.MaterialExpressionComponentMask, -1000, 850, r=False, g=False, b=True, a=True)
    connect(offset_parameter, "RGBA", second_offset, "")
    first_drift = expression(material, unreal.MaterialExpressionAdd, -800, 500)
    connect(first_shift, "", first_drift, "A")
    connect(first_offset, "", first_drift, "B")
    second_drift = expression(material, unreal.MaterialExpressionAdd, -800, 650)
    connect(second_shift, "", second_drift, "A")
    connect(second_offset, "", second_drift, "B")

    # The first copy: drifting one way.
    first_uv = expression(material, unreal.MaterialExpressionAdd, -800, 100)
    connect(uv, "", first_uv, "A")
    connect(first_drift, "", first_uv, "B")
    # The second: a little larger, offset, drifting another way.
    scale = expression(material, unreal.MaterialExpressionConstant, -1000, 250, r=0.87)
    scaled = expression(material, unreal.MaterialExpressionMultiply, -800, 250)
    connect(uv, "", scaled, "A")
    connect(scale, "", scaled, "B")
    offset = expression(material, unreal.MaterialExpressionConstant2Vector, -800, 350, r=0.31, g=0.17)
    offset_uv = expression(material, unreal.MaterialExpressionAdd, -600, 300)
    connect(scaled, "", offset_uv, "A")
    connect(offset, "", offset_uv, "B")
    second_uv = expression(material, unreal.MaterialExpressionAdd, -400, 400)
    connect(offset_uv, "", second_uv, "A")
    connect(second_drift, "", second_uv, "B")

    first = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0,
                       parameter_name="Pattern", texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    connect(first_uv, "", first, "UVs")
    second = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -200, 300,
                        parameter_name="Pattern", texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    connect(second_uv, "", second, "UVs")
    crossing = expression(material, unreal.MaterialExpressionMin, 0, 150)
    connect(first, "R", crossing, "A")
    connect(second, "R", crossing, "B")

    # How level the surface is, from its own normal (the scene's, which a decal may read): facing up
    # shows the ripples; from about 70 degrees of slope, and on faces that turn down (a stone's
    # underside), they are gone. M40: the normal was worked out from the position's change across the
    # screen, which broke along every outline (dots) and could not tell up from down (streaks).
    normals = expression(material, unreal.MaterialExpressionSceneTexture, 0, 1000,
                         scene_texture_id=unreal.SceneTextureId.PPI_WORLD_NORMAL)
    normal_up = expression(material, unreal.MaterialExpressionComponentMask, 200, 1000, r=False, g=False, b=True, a=False)
    connect(normals, "Color", normal_up, "")
    lifted = expression(material, unreal.MaterialExpressionSubtract, 600, 1000, const_b=CAUSTICS_LEVEL_FROM)
    connect(normal_up, "", lifted, "A")
    stretched = expression(material, unreal.MaterialExpressionMultiply, 800, 1000, const_b=CAUSTICS_LEVEL_GAIN)
    connect(lifted, "", stretched, "A")
    level = expression(material, unreal.MaterialExpressionSaturate, 1000, 1000)
    connect(stretched, "", level, "")

    strength = expression(material, unreal.MaterialExpressionScalarParameter, 0, 300, parameter_name="Strength", default_value=0.0)
    brightness = expression(material, unreal.MaterialExpressionScalarParameter, 0, 400, parameter_name="Brightness", default_value=60.0)
    shown = expression(material, unreal.MaterialExpressionMultiply, 200, 200)
    connect(crossing, "", shown, "A")
    connect(strength, "", shown, "B")
    bright = expression(material, unreal.MaterialExpressionMultiply, 400, 250)
    connect(shown, "", bright, "A")
    connect(brightness, "", bright, "B")
    on_level = expression(material, unreal.MaterialExpressionMultiply, 1200, 500)
    connect(bright, "", on_level, "A")
    connect(level, "", on_level, "B")

    tint = expression(material, unreal.MaterialExpressionVectorParameter, 1200, 0,
                      parameter_name="Tint", default_value=unreal.LinearColor(0.9, 0.97, 1.0, 1.0))
    light = expression(material, unreal.MaterialExpressionMultiply, 1400, 200)
    connect(tint, "", light, "A")
    connect(on_level, "", light, "B")
    connect_property(light, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # The added light is Emissive x Opacity: all of it.
    whole = expression(material, unreal.MaterialExpressionConstant, 1400, 400, r=1.0)
    connect_property(whole, "", unreal.MaterialProperty.MP_OPACITY)


def build_glass_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)

    color = expression(material, unreal.MaterialExpressionVectorParameter, -600, 0,
                       parameter_name="Color", default_value=unreal.LinearColor(0.8, 0.95, 1.0, 1.0))
    connect_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = expression(material, unreal.MaterialExpressionConstant, -600, 150, r=0.05)
    connect_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Seen straight on it hides little; at a grazing angle more, as glass does.
    opacity = expression(material, unreal.MaterialExpressionScalarParameter, -600, 250, parameter_name="Opacity", default_value=0.08)
    edge = expression(material, unreal.MaterialExpressionScalarParameter, -600, 350, parameter_name="EdgeOpacity", default_value=0.4)
    fresnel = expression(material, unreal.MaterialExpressionFresnel, -600, 450)
    mix = expression(material, unreal.MaterialExpressionLinearInterpolate, -300, 300)
    connect(opacity, "", mix, "A")
    connect(edge, "", mix, "B")
    connect(fresnel, "", mix, "Alpha")
    connect_property(mix, "", unreal.MaterialProperty.MP_OPACITY)


def build_substrate_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("tangent_space_normal", False)

    # Each face of the substrate's box takes the sand along two world axes: the top along X and Y,
    # a side along its own horizontal (the normal turned a quarter about Z) and Z. The box's faces
    # are flat, so a face's normal says which.
    position = expression(material, unreal.MaterialExpressionWorldPosition, -1600, 0,
                          world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    normal = expression(material, unreal.MaterialExpressionVertexNormalWS, -1600, 300)
    normal_x = expression(material, unreal.MaterialExpressionComponentMask, -1400, 250, r=True, g=False, b=False, a=False)
    connect(normal, "", normal_x, "")
    normal_y = expression(material, unreal.MaterialExpressionComponentMask, -1400, 350, r=False, g=True, b=False, a=False)
    connect(normal, "", normal_y, "")
    normal_z = expression(material, unreal.MaterialExpressionComponentMask, -1400, 450, r=False, g=False, b=True, a=False)
    connect(normal, "", normal_z, "")
    upness = expression(material, unreal.MaterialExpressionAbs, -1250, 450)
    connect(normal_z, "", upness, "")
    over_half = expression(material, unreal.MaterialExpressionSubtract, -1100, 450, const_b=0.5)
    connect(upness, "", over_half, "A")
    sharpened = expression(material, unreal.MaterialExpressionMultiply, -950, 450, const_b=1000.0)
    connect(over_half, "", sharpened, "A")
    top = expression(material, unreal.MaterialExpressionSaturate, -800, 450)
    connect(sharpened, "", top, "")
    minus_y = expression(material, unreal.MaterialExpressionMultiply, -1250, 300, const_b=-1.0)
    connect(normal_y, "", minus_y, "A")
    side_xy = expression(material, unreal.MaterialExpressionAppendVector, -1100, 250)
    connect(minus_y, "", side_xy, "A")
    connect(normal_x, "", side_xy, "B")
    zero = expression(material, unreal.MaterialExpressionConstant, -1100, 350, r=0.0)
    side = expression(material, unreal.MaterialExpressionAppendVector, -950, 250)
    connect(side_xy, "", side, "A")
    connect(zero, "", side, "B")
    world_x = expression(material, unreal.MaterialExpressionConstant3Vector, -950, 600, constant=unreal.LinearColor(1.0, 0.0, 0.0, 0.0))
    world_y = expression(material, unreal.MaterialExpressionConstant3Vector, -950, 700, constant=unreal.LinearColor(0.0, 1.0, 0.0, 0.0))
    world_z = expression(material, unreal.MaterialExpressionConstant3Vector, -950, 800, constant=unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
    u_axis = expression(material, unreal.MaterialExpressionLinearInterpolate, -650, 250)
    connect(side, "", u_axis, "A")
    connect(world_x, "", u_axis, "B")
    connect(top, "", u_axis, "Alpha")
    v_axis = expression(material, unreal.MaterialExpressionLinearInterpolate, -650, 600)
    connect(world_z, "", v_axis, "A")
    connect(world_y, "", v_axis, "B")
    connect(top, "", v_axis, "Alpha")
    u = expression(material, unreal.MaterialExpressionDotProduct, -500, 100)
    connect(position, "", u, "A")
    connect(u_axis, "", u, "B")
    v = expression(material, unreal.MaterialExpressionDotProduct, -500, 200)
    connect(position, "", v, "A")
    connect(v_axis, "", v, "B")
    uv_cm = expression(material, unreal.MaterialExpressionAppendVector, -350, 150)
    connect(u, "", uv_cm, "A")
    connect(v, "", uv_cm, "B")
    tile = expression(material, unreal.MaterialExpressionScalarParameter, -350, 300, parameter_name="TileCm", default_value=SAND_TILE_CM)
    uv = expression(material, unreal.MaterialExpressionDivide, -200, 150)
    connect(uv_cm, "", uv, "A")
    connect(tile, "", uv, "B")

    colors = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, 0, 0, parameter_name="Albedo",
                        texture=default_texture(), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    connect(uv, "", colors, "UVs")
    connect_property(colors, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    connect_property(colors, "A", unreal.MaterialProperty.MP_ROUGHNESS)

    # Its sides glow with the tank's light (M42): the light carried down through the sand behind
    # the glass, which this renderer does not work out. The faces seen through the glass face away
    # from both of the tank's lights, so they read as a dark band. The glow is in the sand's own
    # colour, brightest at the top of the box and fading to SAND_SIDE_GLOW_BOTTOM_SHARE at its
    # bottom (local position: the unit cube's -50..50). The top, lit directly, does not glow.
    # SideGlow is 0 in the dark.
    local = expression(material, unreal.MaterialExpressionLocalPosition, -650, 1000)
    height = expression(material, unreal.MaterialExpressionComponentMask, -500, 1000, r=False, g=False, b=True, a=False)
    connect(local, "", height, "")
    scaled_height = expression(material, unreal.MaterialExpressionMultiply, -350, 1000, const_b=0.01)
    connect(height, "", scaled_height, "A")
    raised = expression(material, unreal.MaterialExpressionAdd, -200, 1000, const_b=0.5)
    connect(scaled_height, "", raised, "A")
    up = expression(material, unreal.MaterialExpressionSaturate, -50, 1000)
    connect(raised, "", up, "")
    depth_fade = expression(material, unreal.MaterialExpressionLinearInterpolate, 100, 1000,
                            const_a=SAND_SIDE_GLOW_BOTTOM_SHARE, const_b=1.0)
    connect(up, "", depth_fade, "Alpha")
    sides = expression(material, unreal.MaterialExpressionSubtract, -650, 850, const_a=1.0)
    connect(top, "", sides, "B")
    shape = expression(material, unreal.MaterialExpressionMultiply, 250, 900)
    connect(sides, "", shape, "A")
    connect(depth_fade, "", shape, "B")
    side_glow = expression(material, unreal.MaterialExpressionScalarParameter, 250, 750, parameter_name="SideGlow", default_value=0.0)
    strength = expression(material, unreal.MaterialExpressionMultiply, 400, 850)
    connect(shape, "", strength, "A")
    connect(side_glow, "", strength, "B")
    glow = expression(material, unreal.MaterialExpressionMultiply, 550, 700)
    connect(colors, "RGB", glow, "A")
    connect(strength, "", glow, "B")
    connect_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    # The sand's normal, from the tile's (0.5 + 0.5 n) along the face's two axes and its normal.
    flat = unreal.load_asset(FLAT_NORMAL_TEXTURE)
    if flat is None or flat.get_editor_property("srgb"):
        raise BuildError(f"{FLAT_NORMAL_TEXTURE} is missing or sRGB: the Normal parameter needs a linear default.")
    tile_normals = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, 0, 300, parameter_name="Normal",
                              texture=flat, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    connect(uv, "", tile_normals, "UVs")
    doubled = expression(material, unreal.MaterialExpressionMultiply, 200, 300, const_b=2.0)
    connect(tile_normals, "RGB", doubled, "A")
    unpacked = expression(material, unreal.MaterialExpressionSubtract, 350, 300, const_b=1.0)
    connect(doubled, "", unpacked, "A")
    along_u = expression(material, unreal.MaterialExpressionComponentMask, 500, 250, r=True, g=False, b=False, a=False)
    connect(unpacked, "", along_u, "")
    along_v = expression(material, unreal.MaterialExpressionComponentMask, 500, 350, r=False, g=True, b=False, a=False)
    connect(unpacked, "", along_v, "")
    out_of = expression(material, unreal.MaterialExpressionComponentMask, 500, 450, r=False, g=False, b=True, a=False)
    connect(unpacked, "", out_of, "")
    on_u = expression(material, unreal.MaterialExpressionMultiply, 650, 250)
    connect(u_axis, "", on_u, "A")
    connect(along_u, "", on_u, "B")
    on_v = expression(material, unreal.MaterialExpressionMultiply, 650, 350)
    connect(v_axis, "", on_v, "A")
    connect(along_v, "", on_v, "B")
    on_normal = expression(material, unreal.MaterialExpressionMultiply, 650, 450)
    connect(normal, "", on_normal, "A")
    connect(out_of, "", on_normal, "B")
    in_plane = expression(material, unreal.MaterialExpressionAdd, 800, 300)
    connect(on_u, "", in_plane, "A")
    connect(on_v, "", in_plane, "B")
    summed = expression(material, unreal.MaterialExpressionAdd, 950, 350)
    connect(in_plane, "", summed, "A")
    connect(on_normal, "", summed, "B")
    world_normal = expression(material, unreal.MaterialExpressionNormalize, 1100, 350)
    connect(summed, "", world_normal, "")
    connect_property(world_normal, "", unreal.MaterialProperty.MP_NORMAL)


def build_backdrop_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)

    color = expression(material, unreal.MaterialExpressionVectorParameter, -800, 0, parameter_name="Color",
                       default_value=unreal.LinearColor(0.006, 0.025, 0.04, 1.0))
    connect_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = expression(material, unreal.MaterialExpressionConstant, -800, 150, r=0.9)
    connect_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # The glow's shape across the panel, in the unit cube's own space (-50..50): brightest at the
    # bottom (just above the sand), fading upward and toward the sides.
    local = expression(material, unreal.MaterialExpressionLocalPosition, -1400, 400)
    height = expression(material, unreal.MaterialExpressionComponentMask, -1200, 350, r=False, g=False, b=True, a=False)
    connect(local, "", height, "")
    across = expression(material, unreal.MaterialExpressionComponentMask, -1200, 500, r=False, g=True, b=False, a=False)
    connect(local, "", across, "")
    scaled_height = expression(material, unreal.MaterialExpressionMultiply, -1050, 350, const_b=0.01)
    connect(height, "", scaled_height, "A")
    raised = expression(material, unreal.MaterialExpressionAdd, -900, 350, const_b=0.5)
    connect(scaled_height, "", raised, "A")
    up = expression(material, unreal.MaterialExpressionSaturate, -750, 350)
    connect(raised, "", up, "")
    vertical = expression(material, unreal.MaterialExpressionLinearInterpolate, -600, 350, const_a=1.0, const_b=BACKDROP_TOP_SHARE)
    connect(up, "", vertical, "Alpha")
    side = expression(material, unreal.MaterialExpressionMultiply, -1050, 500, const_b=0.02)
    connect(across, "", side, "A")
    side_squared = expression(material, unreal.MaterialExpressionMultiply, -900, 500)
    connect(side, "", side_squared, "A")
    connect(side, "", side_squared, "B")
    fade = expression(material, unreal.MaterialExpressionMultiply, -750, 500, const_b=BACKDROP_SIDE_FADE)
    connect(side_squared, "", fade, "A")
    sideways = expression(material, unreal.MaterialExpressionSubtract, -600, 500, const_a=1.0)
    connect(fade, "", sideways, "B")
    shape = expression(material, unreal.MaterialExpressionMultiply, -450, 400)
    connect(vertical, "", shape, "A")
    connect(sideways, "", shape, "B")
    glow = expression(material, unreal.MaterialExpressionScalarParameter, -600, 200, parameter_name="Glow", default_value=0.0)
    # The glow in its own colour: the backdrop's clean blue, which the tank actor dims as an algae
    # film covers the glass (Color, the surface's, turns green with the film).
    glow_color = expression(material, unreal.MaterialExpressionVectorParameter, -800, 250, parameter_name="GlowColor",
                            default_value=unreal.LinearColor(0.006, 0.025, 0.04, 1.0))
    lit = expression(material, unreal.MaterialExpressionMultiply, -450, 150)
    connect(glow_color, "", lit, "A")
    connect(glow, "", lit, "B")
    emissive = expression(material, unreal.MaterialExpressionMultiply, -250, 250)
    connect(lit, "", emissive, "A")
    connect(shape, "", emissive, "B")
    connect_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def build_bubble_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    MEL.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)

    # Light caught on a bubble: a bright rim (Fresnel), a highlight on its top toward the viewer,
    # and a little in its middle; added to what is behind it.
    color = expression(material, unreal.MaterialExpressionVectorParameter, -800, 0, parameter_name="Color",
                       default_value=unreal.LinearColor(0.85, 0.92, 0.95, 1.0))
    brightness = expression(material, unreal.MaterialExpressionScalarParameter, -800, 150, parameter_name="Brightness", default_value=1.0)
    rim = expression(material, unreal.MaterialExpressionFresnel, -800, 300, exponent=BUBBLE_RIM_EXPONENT, base_reflect_fraction=0.0)
    camera = expression(material, unreal.MaterialExpressionCameraVectorWS, -1200, 450)
    up = expression(material, unreal.MaterialExpressionConstant3Vector, -1200, 550, constant=unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
    halfway = expression(material, unreal.MaterialExpressionAdd, -1050, 500)
    connect(camera, "", halfway, "A")
    connect(up, "", halfway, "B")
    toward = expression(material, unreal.MaterialExpressionNormalize, -900, 500)
    connect(halfway, "", toward, "")
    normal = expression(material, unreal.MaterialExpressionVertexNormalWS, -900, 650)
    facing = expression(material, unreal.MaterialExpressionDotProduct, -750, 550)
    connect(normal, "", facing, "A")
    connect(toward, "", facing, "B")
    facing_up = expression(material, unreal.MaterialExpressionSaturate, -600, 550)
    connect(facing, "", facing_up, "")
    highlight = expression(material, unreal.MaterialExpressionPower, -450, 550, const_exponent=BUBBLE_HIGHLIGHT_EXPONENT)
    connect(facing_up, "", highlight, "Base")
    caught = expression(material, unreal.MaterialExpressionAdd, -450, 350)
    connect(rim, "", caught, "A")
    connect(highlight, "", caught, "B")
    shine = expression(material, unreal.MaterialExpressionAdd, -300, 350, const_b=BUBBLE_CORE)
    connect(caught, "", shine, "A")
    lit = expression(material, unreal.MaterialExpressionMultiply, -450, 100)
    connect(color, "", lit, "A")
    connect(brightness, "", lit, "B")
    emissive = expression(material, unreal.MaterialExpressionMultiply, -150, 200)
    connect(lit, "", emissive, "A")
    connect(shine, "", emissive, "B")
    connect_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def build_equipment_graph(material):
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    MEL.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)

    # Each part's look from its instance's custom data (AquariaEquipmentLook): R, G, B, roughness, metallic.
    def custom_data(index, default, y):
        return expression(material, unreal.MaterialExpressionPerInstanceCustomData, -800, y, data_index=index, const_default_value=default)

    red = custom_data(0, 0.05, 0)
    green = custom_data(1, 0.05, 100)
    blue = custom_data(2, 0.05, 200)
    red_green = expression(material, unreal.MaterialExpressionAppendVector, -600, 50)
    connect(red, "", red_green, "A")
    connect(green, "", red_green, "B")
    color = expression(material, unreal.MaterialExpressionAppendVector, -450, 100)
    connect(red_green, "", color, "A")
    connect(blue, "", color, "B")
    # Shaded by the art's vertex colour (white on the engine cylinder, which has none).
    shades = expression(material, unreal.MaterialExpressionVertexColor, -650, -150)
    linear = expression(material, unreal.MaterialExpressionPower, -450, -150, const_exponent=SRGB_DECODE_EXPONENT)
    connect(shades, "", linear, "Base")
    shaded = expression(material, unreal.MaterialExpressionMultiply, -250, 0)
    connect(color, "", shaded, "A")
    connect(linear, "", shaded, "B")
    connect_property(shaded, "", unreal.MaterialProperty.MP_BASE_COLOR)
    connect_property(custom_data(3, 0.5, 350), "", unreal.MaterialProperty.MP_ROUGHNESS)
    connect_property(custom_data(4, 0.0, 450), "", unreal.MaterialProperty.MP_METALLIC)


GRAPH_BUILDERS = {
    CAUSTICS_NAME: build_caustics_graph,
    GLASS_NAME: build_glass_graph,
    SUBSTRATE_NAME: build_substrate_graph,
    BACKDROP_NAME: build_backdrop_graph,
    BUBBLE_NAME: build_bubble_graph,
    EQUIPMENT_NAME: build_equipment_graph,
}


def build_material(name, problems_with, build_graph):
    path = f"{EFFECTS_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if isinstance(material, unreal.Material):
            problems = problems_with(material)
            errors = [] if problems else compile_errors(material)
            if errors:
                problems.append(f"it does not compile: {'; '.join(errors)}")
            if not problems:
                unreal.log(f"[AQUARIA] {path} unchanged ({compiled(material)})")
                return
            unreal.log_warning(f"[AQUARIA] {path} is rebuilt: {'; '.join(problems)}.")
        else:
            raise BuildError(f"{path} exists but is a {type(material).__name__}, not a Material.")
        if not unreal.EditorAssetLibrary.delete_asset(path):
            raise BuildError(f"could not delete {path} to rebuild it.")

    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, EFFECTS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise BuildError(f"could not create {path}.")
    build_graph(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, GRAPH_TAG, graph_version(name))
    MEL.layout_material_expressions(material)
    errors = [str(error) for error in MEL.recompile_material(material)]
    if errors:
        raise BuildError(f"{path} does not compile: {'; '.join(errors)}")
    problems = problems_with(material)
    if problems:
        raise BuildError(f"{path} was built wrong: {'; '.join(problems)}.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(material, False):
        raise BuildError(f"could not save {path}.")
    unreal.log(f"[AQUARIA] {path} created ({MEL.get_num_material_expressions(material)} expressions; {compiled(material)})")


try:
    if not RENDERING:
        unreal.log_warning("[AQUARIA] BuildEffects: no graphics device (-nullrhi), so no shader was compiled; run with -Render to check the material compiles.")
    build_material(CAUSTICS_NAME, caustics_problems, build_caustics_graph)
    build_material(GLASS_NAME, glass_problems, build_glass_graph)
    build_material(SUBSTRATE_NAME, substrate_problems, build_substrate_graph)
    build_material(BACKDROP_NAME, backdrop_problems, build_backdrop_graph)
    build_material(BUBBLE_NAME, bubble_problems, build_bubble_graph)
    build_material(EQUIPMENT_NAME, equipment_problems, build_equipment_graph)
    unreal.log("[AQUARIA] BuildEffects OK")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] BuildEffects FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
