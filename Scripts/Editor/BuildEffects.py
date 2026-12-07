"""Build AQUARIA's effect materials (M27, M28). Safe to run repeatedly.

- /Game/Aquaria/Effects/M_AquariaCaustics: the light's ripples on an aquarium's bottom, a deferred
  decal material (translucent) that adds light (emissive only, M28): the ripples brighten what they
  fall on rather than tinting it, and fade on steep faces (a slope's normal is found from how the
  surface's position changes across the screen), where light from above would streak. The pattern is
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

An existing material with the right domain, blend mode, lighting and parameters, which compiles, is
left as it is, so a second run changes no file. One that differs or does not compile is rebuilt. To
rebuild after changing a graph below, delete the asset first.

The material's shaders are compiled only with a real graphics device: run with -Render (offscreen,
no window), which checks that it compiles. Without it (-nullrhi) nothing is compiled, and the
script says so with a warning.
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Render -Script Scripts/Editor/BuildEffects.py
The log ends with "[AQUARIA] BuildEffects OK" or "[AQUARIA] BuildEffects FAILED".
"""

import unreal

EFFECTS_PATH = "/Game/Aquaria/Effects"
CAUSTICS_NAME = "M_AquariaCaustics"
GLASS_NAME = "M_AquariaGlass"
SCALARS = {"Speed", "Strength", "Brightness"}
VECTORS = {"Tiles", "Tint", "Offset", "Ways"}
GLASS_SCALARS = {"Opacity", "EdgeOpacity"}
GLASS_VECTORS = {"Color"}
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


def caustics_problems(material):
    problems = []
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
    problems = []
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

    # How level the surface is: its normal from the position's change across the screen (a decal
    # has no surface normal of its own). Flat (up) shows the ripples; from about 70 degrees of slope
    # they are gone.
    position = expression(material, unreal.MaterialExpressionWorldPosition, -600, 1000,
                          world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    across = expression(material, unreal.MaterialExpressionDDX, -400, 950)
    connect(position, "", across, "")
    down = expression(material, unreal.MaterialExpressionDDY, -400, 1050)
    connect(position, "", down, "")
    perpendicular = expression(material, unreal.MaterialExpressionCrossProduct, -200, 1000)
    connect(across, "", perpendicular, "A")
    connect(down, "", perpendicular, "B")
    normal = expression(material, unreal.MaterialExpressionNormalize, 0, 1000)
    connect(perpendicular, "", normal, "")
    normal_up = expression(material, unreal.MaterialExpressionComponentMask, 200, 1000, r=False, g=False, b=True, a=False)
    connect(normal, "", normal_up, "")
    upness = expression(material, unreal.MaterialExpressionAbs, 400, 1000)
    connect(normal_up, "", upness, "")
    lifted = expression(material, unreal.MaterialExpressionSubtract, 600, 1000, const_b=0.35)
    connect(upness, "", lifted, "A")
    stretched = expression(material, unreal.MaterialExpressionMultiply, 800, 1000, const_b=2.0)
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
    unreal.log("[AQUARIA] BuildEffects OK")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] BuildEffects FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
