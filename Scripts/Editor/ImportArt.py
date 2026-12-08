"""Import AQUARIA's art (M37): the meshes Scripts/Art/Blender made, and the materials they draw with.
Safe to run repeatedly.

- /Game/Aquaria/Art/Materials/M_AquariaScape: opaque and lit, its colour the mesh's vertex colour
  and its roughness the vertex alpha mapped to 0.25..0.95 (aquaria_art.py's ROUGHNESS_MIN/MAX).
  Used with instanced static meshes (the tank draws its items so). The vertex colour reaches the
  shader as the FBX's bytes: Blender writes them sRGB-encoded (fine steps in dark colours),
  Interchange keeps them (its FBX parser reads them as sRGB, the mesh build writes them back as
  sRGB) and the vertex factory does not decode them, so the material does (a power of 2.2).
- Art/Export/Scape/<name>.fbx -> /Game/Aquaria/Art/Scape/<name> (static mesh), drawn with
  M_AquariaScape. Data/scape_items.json names them (an item's "meshes"); run this before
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

import json
import os

import unreal

ART_PATH = "/Game/Aquaria/Art"
MATERIALS_PATH = f"{ART_PATH}/Materials"
SCAPE_MATERIAL = "M_AquariaScape"
# Export folder (under Art/Export) -> the material its meshes draw with.
KINDS = {"Scape": SCAPE_MATERIAL}
GEOMETRY_TAG = "AquariaGeometry"
# The unit box's half size, cm, and the slack allowed: the generators let a vertex lie 0.2 cm
# outside its envelope (aquaria_art.py's ENVELOPE_TOLERANCE), and the FBX round trip rounds. The
# art test (Aquaria.Art.ScapeMeshes) allows the same.
UNIT_HALF_CM = 50.0
BOUNDS_SLACK_CM = 0.25
# aquaria_art.py: vertex alpha 0..1 is roughness ROUGHNESS_MIN..ROUGHNESS_MAX.
ROUGHNESS_MIN = 0.25
ROUGHNESS_MAX = 0.95
MAX_TRIANGLES = 25000
# The materials' graphs' version, kept in their metadata: a material of another version is rebuilt
# in place (so the meshes that use it keep it). Raise it when a graph below changes.
GRAPH_TAG = "AquariaGraphVersion"
GRAPH_VERSION = "2"
SRGB_DECODE_EXPONENT = 2.2

MEL = unreal.MaterialEditingLibrary
RENDERING = "-nullrhi" not in unreal.SystemLibrary.get_command_line().lower()


class ArtError(RuntimeError):
    pass


def project_file(*parts):
    return os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), *parts))


# --- Materials -------------------------------------------------------------------------------

def expression(material, cls, x, y, **properties):
    node = MEL.create_material_expression(material, cls, x, y)
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def compile_errors(material):
    if not RENDERING:
        return []
    return [str(error) for error in MEL.recompile_material(material) or []]


def scape_problems(material):
    problems = []
    if unreal.EditorAssetLibrary.get_metadata_tag(material, GRAPH_TAG) != GRAPH_VERSION:
        problems.append(f"its graph is not version {GRAPH_VERSION}")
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


def build_material(name, problems_with, build_graph):
    path = f"{MATERIALS_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(material, unreal.Material):
            raise ArtError(f"{path} exists but is a {type(material).__name__}, not a Material.")
        problems = problems_with(material)
        errors = [] if problems else compile_errors(material)
        if errors:
            problems.append(f"it does not compile: {'; '.join(errors)}")
        if not problems:
            unreal.log(f"[AQUARIA] {path} unchanged")
            return material
        unreal.log_warning(f"[AQUARIA] {path} is rebuilt in place: {'; '.join(problems)}.")
        MEL.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIALS_PATH, unreal.Material, unreal.MaterialFactoryNew())
        if material is None:
            raise ArtError(f"could not create {path}.")
    build_graph(material)
    unreal.EditorAssetLibrary.set_metadata_tag(material, GRAPH_TAG, GRAPH_VERSION)
    MEL.layout_material_expressions(material)
    errors = [str(error) for error in MEL.recompile_material(material) or []] if RENDERING else []
    if not RENDERING:
        MEL.recompile_material(material)
    if errors:
        raise ArtError(f"{path} does not compile: {'; '.join(errors)}")
    problems = problems_with(material)
    if problems:
        raise ArtError(f"{path} was built wrong: {'; '.join(problems)}.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(material, False):
        raise ArtError(f"could not save {path}.")
    unreal.log(f"[AQUARIA] {path} built ({MEL.get_num_material_expressions(material)} expressions, graph version {GRAPH_VERSION})")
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


def configure_mesh(mesh, material):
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
    configure_mesh(mesh, material)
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


def import_kind(kind, material):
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
        counts[import_mesh(fbx_path, folder, name, material, record)] += 1
    # Meshes whose source is gone are reported, not deleted: the data may still name them.
    for path in unreal.EditorAssetLibrary.list_assets(folder, recursive=False, include_folder=False):
        asset_name = path.rsplit("/", 1)[-1].split(".")[0]
        if asset_name not in names:
            unreal.log_warning(f"[AQUARIA] {folder}/{asset_name} has no source in {source}; delete it if nothing names it.")
    return counts


try:
    if not RENDERING:
        unreal.log_warning("[AQUARIA] ImportArt: no graphics device (-nullrhi), so no shader was compiled; run with -Render to check the materials compile.")
    materials = {SCAPE_MATERIAL: build_material(SCAPE_MATERIAL, scape_problems, build_scape_graph)}
    summary = []
    for kind, material_name in KINDS.items():
        counts = import_kind(kind, materials[material_name])
        summary.append(f"{kind}: {counts['imported']} imported, {counts['unchanged']} unchanged")
    unreal.log(f"[AQUARIA] ImportArt OK ({'; '.join(summary)})")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] ImportArt FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
