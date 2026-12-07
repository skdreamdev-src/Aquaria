"""Build AQUARIA's effect materials (M27). Safe to run repeatedly.

- /Game/Aquaria/Effects/M_AquariaCaustics: the light's ripples on an aquarium's bottom, a deferred
  decal material (translucent). The pattern is made in code at run time (AquariaCaustics::MakePattern)
  and set on the material's Pattern texture parameter; the game ships no texture for it.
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
    Strength (scalar)   its opacity (0 hides it)
    Tint     (vector)   its colour
  Two copies of the pattern drift in different ways (Ways) at different scales; where they cross
  (their minimum) the curves are thin and shift, as ripples do.

An existing material with the right domain, blend mode and parameters, which compiles, is left as
it is, so a second run changes no file. One that differs or does not compile is rebuilt. To rebuild
after changing the graph below, delete the asset first.

The material's shaders are compiled only with a real graphics device: run with -Render (offscreen,
no window), which checks that it compiles. Without it (-nullrhi) nothing is compiled, and the
script says so with a warning.
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Render -Script Scripts/Editor/BuildEffects.py
The log ends with "[AQUARIA] BuildEffects OK" or "[AQUARIA] BuildEffects FAILED".
"""

import unreal

EFFECTS_PATH = "/Game/Aquaria/Effects"
CAUSTICS_NAME = "M_AquariaCaustics"
SCALARS = {"Speed", "Strength"}
VECTORS = {"Tiles", "Tint", "Offset", "Ways"}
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


def problems_with(material):
    problems = []
    if material.get_editor_property("material_domain") != unreal.MaterialDomain.MD_DEFERRED_DECAL:
        problems.append("its domain is not Deferred Decal")
    if material.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_TRANSLUCENT:
        problems.append("its blend mode is not Translucent")
    for kind, wanted, found in (("scalar", SCALARS, names(MEL.get_scalar_parameter_names(material))),
                                ("vector", VECTORS, names(MEL.get_vector_parameter_names(material))),
                                ("texture", TEXTURES, names(MEL.get_texture_parameter_names(material)))):
        missing = sorted(wanted - found)
        if missing:
            problems.append(f"it has no {kind} parameter {', '.join(missing)}")
    return problems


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

    strength = expression(material, unreal.MaterialExpressionScalarParameter, 0, 300, parameter_name="Strength", default_value=0.0)
    opacity = expression(material, unreal.MaterialExpressionMultiply, 200, 200)
    connect(crossing, "", opacity, "A")
    connect(strength, "", opacity, "B")
    connect_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)

    tint = expression(material, unreal.MaterialExpressionVectorParameter, 200, 0,
                      parameter_name="Tint", default_value=unreal.LinearColor(0.9, 0.97, 1.0, 1.0))
    connect_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)


def build_caustics():
    path = f"{EFFECTS_PATH}/{CAUSTICS_NAME}"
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

    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(CAUSTICS_NAME, EFFECTS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise BuildError(f"could not create {path}.")
    build_caustics_graph(material)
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
    build_caustics()
    unreal.log("[AQUARIA] BuildEffects OK")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] BuildEffects FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
