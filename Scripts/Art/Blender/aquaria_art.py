"""Shared helpers for AQUARIA's Blender art generators (M37). Blender 5.3, run headless by
Scripts/RunBlender.ps1; the generators import this module from their own folder.

The game's art is made in code, like the icon (Scripts/Art/MakeIcon.py): every mesh is built from
a seed by a generator script, so it is original, reviewable and can be made again. The scripts are
the source; the .blend a generator saves (Saved/Art) is for looking at, not for editing.

Units and axes (checked with an asymmetric test mesh, DEVELOPMENT_LOG M37):
  - 1 Blender unit (metre) is 100 cm in Unreal (the FBX export's unit scale).
  - Blender +X is Unreal +X, Blender +Y is Unreal -Y, Z is up in both.
An item's mesh is authored in "item space": X depth (front to back), Y width, Z up, inside the
100 cm unit box of its placeholder shape ([-0.5, 0.5] on each axis, pivot at the centre), so the
game's placement transform (AquariaScapePlacement::GetShapeTransform) sizes it exactly as it sized
the engine shape it replaces. item_to_blender() maps item space to Blender's axes; for a Lying item
(a branch) it also undoes the roll the game gives the engine's upright cylinder.

Vertex colours carry the albedo in linear RGB and the roughness in alpha (0.25..0.95 mapped to
0..1, ROUGHNESS_MIN/MAX: the art material reads them the same way). No textures yet.

A plant's mesh also carries how far each vertex sways in the water (0 at the roots, 1 where it
sways most), in a second UV channel named "Sway" (its U): the plant material moves the vertex by
that share of its sway (M38). Plants are authored in centimetres from their item's size
(item_size, read from Data/scape_items.json) and put into the unit box by cm_to_unit.

A fish's mesh (M39) is authored in the fish-local frame (shape "fish": X forward, Y right, Z up,
origin at the fish's centre) for a fish 1 unit (100 cm) long, which the game scales to the fish's
length. Its second UV channel, "Bend", holds u along the fish (0 at the snout, 1 at the tail's tip;
its U): the fish material bends the fish sideways by it.

Each export writes <name>.fbx and <name>.json (the geometry's hash, counts, bounds and shape). An
FBX whose geometry is unchanged is left as it is (FBX files carry their export time), so running a
generator again changes no file and Scripts/Editor/ImportArt.py has nothing to reimport.
"""

import hashlib
import json
import math
import os
import random
import struct
import sys

import bmesh
import bpy
from mathutils import Vector, noise

ROUGHNESS_MIN = 0.25
ROUGHNESS_MAX = 0.95
GENERATOR_VERSION = 1

# The FBX export settings for every AQUARIA mesh (ART_AND_ASSET_PIPELINE.md §6 asks that they are
# recorded): metres to centimetres by the file's unit, smoothing from the faces, vertex colours as
# sRGB bytes (Unreal reads them back to linear), no animation, no leaf bones.
FBX_SETTINGS = dict(
    use_selection=True,
    object_types={'MESH'},
    apply_unit_scale=True,
    apply_scale_options='FBX_SCALE_UNITS',
    mesh_smooth_type='FACE',
    use_mesh_modifiers=True,
    colors_type='SRGB',
    add_leaf_bones=False,
    bake_anim=False,
    axis_forward='-Z',
    axis_up='Y',
)

# How far a vertex may lie outside its shape's envelope, in unit-box units (0.002 = 0.2 mm on a
# 10 cm item): rounding only.
ENVELOPE_TOLERANCE = 0.002

# The plants' sway (M38). The plant material moves a vertex of sway 1 at most this far sideways, in
# cm: Scripts/Editor/ImportArt.py's PLANT_SWAY_CM x |(1, PLANT_SWAY_SIDE)| (1.6 x 1.118 = 1.79),
# which it checks against the reach a mesh's record says it was made for. The placement rules keep
# an item's footprint GLASS_CLEARANCE_CM from the glass (AquariaScapePlacement::GlassClearanceCm):
# a plant's sway is limited so that, even at its item's smallest scale, no leaf comes nearer the
# glass than GLASS_GAP_CM.
SWAY_REACH_CM = 1.8
GLASS_CLEARANCE_CM = 0.5
GLASS_GAP_CM = 0.1


class ArtError(RuntimeError):
    pass


# --- Arguments -------------------------------------------------------------------------------

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))


def arguments(default_out, script_name):
    """The generator's arguments after '--': --out <folder>, --blend <file>, --only <name,...>.

    --out defaults to default_out (relative to the repository root), --blend to
    Saved/Art/<script_name>.blend.
    """
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    result = {"out": os.path.join(REPO_ROOT, default_out), "blend": os.path.join(REPO_ROOT, "Saved", "Art", script_name + ".blend"), "only": None}
    index = 0
    while index < len(argv):
        key = argv[index]
        if key in ("--out", "--blend", "--only") and index + 1 < len(argv):
            result[key[2:]] = argv[index + 1]
            index += 2
        else:
            raise ArtError(f"unknown argument {key!r} (expected --out <folder>, --blend <file>, --only <names>)")
    if result["only"]:
        result["only"] = set(name.strip() for name in result["only"].split(",") if name.strip())
    return result


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


# --- Noise -----------------------------------------------------------------------------------

def seed_offset(seed):
    """A point far from the origin for this seed: noise sampled around it differs per seed."""
    rng = random.Random(seed)
    return Vector((rng.uniform(-500.0, 500.0), rng.uniform(-500.0, 500.0), rng.uniform(-500.0, 500.0)))


def fbm(point, octaves=4, lacunarity=2.0, gain=0.5):
    """Fractal noise, about -1..1."""
    total = 0.0
    amplitude = 1.0
    frequency = 1.0
    norm = 0.0
    for _ in range(octaves):
        total += amplitude * noise.noise(point * frequency, noise_basis='PERLIN_NEW')
        norm += amplitude
        amplitude *= gain
        frequency *= lacunarity
    return total / norm


def fbm01(point, octaves=4):
    return clamp(fbm(point, octaves) * 0.5 + 0.5, 0.0, 1.0)


def ridged(point, octaves=4):
    """Ridged noise, 0..1: sharp crests where the noise crosses zero."""
    total = 0.0
    amplitude = 1.0
    frequency = 1.0
    norm = 0.0
    for _ in range(octaves):
        total += amplitude * (1.0 - abs(noise.noise(point * frequency, noise_basis='PERLIN_NEW')))
        norm += amplitude
        amplitude *= 0.5
        frequency *= 2.0
    return total / norm


def cells(point):
    """Distance to the nearest Voronoi cell point and the next (F1, F2)."""
    distances, _points = noise.voronoi(point, distance_metric='DISTANCE')
    return distances[0], distances[1]


def clamp(value, low, high):
    return low if value < low else high if value > high else value


def smoothstep(edge0, edge1, value):
    t = clamp((value - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def mix(color_a, color_b, t):
    return tuple(lerp(a, b, t) for a, b in zip(color_a, color_b))


def scale_color(color, factor):
    return tuple(c * factor for c in color)


def hash01(*values):
    """A stable 0..1 number from integers (layer indices and the like)."""
    data = struct.pack(f"<{len(values)}i", *values)
    return int.from_bytes(hashlib.sha256(data).digest()[:4], "little") / 0xFFFFFFFF


# --- Axes and envelopes ----------------------------------------------------------------------

def item_to_blender(point, shape):
    """Item space (X depth, Y width, Z up; for 'lying', Y is the length) to Blender coordinates."""
    x, y, z = point
    if shape == "lying":
        # The game rolls the upright cylinder +90 deg about X: mesh (x, y, z) -> item (x, -z, y), so
        # mesh = (x, z, -y) in Unreal's axes, and Blender's Y is Unreal's -Y.
        return Vector((x, -z, -y))
    return Vector((x, -y, z))


def blender_to_item(point, shape):
    x, y, z = point
    if shape == "lying":
        return Vector((x, -z, -y))
    return Vector((x, -y, z))


def envelope_excess(point, shape):
    """How far an item-space point lies outside its shape's envelope (0 inside), unit-box units."""
    x, y, z = point
    box = max(abs(x) - 0.5, abs(y) - 0.5, abs(z) - 0.5, 0.0)
    if shape == "rounded":
        # The engine sphere stretched to the box: an ellipsoid touching the box's faces.
        return max(box, math.sqrt(x * x + y * y + z * z) - 0.5, 0.0)
    if shape == "upright":
        return max(box, math.hypot(x, y) - 0.5, 0.0)
    if shape == "lying":
        return max(box, math.hypot(x, z) - 0.5, 0.0)
    if shape == "cone":
        # Base radius 0.5 at z -0.5, point at z +0.5.
        return max(box, math.hypot(x, y) - (0.5 - z) * 0.5, 0.0)
    return box  # block


# --- Items ---------------------------------------------------------------------------------

def item_data(item_id):
    """An item's entry in Data/scape_items.json."""
    with open(os.path.join(REPO_ROOT, "Data", "scape_items.json"), encoding="utf-8") as handle:
        for item in json.load(handle)["items"]:
            if item["id"] == item_id:
                return item
    raise ArtError(f"Data/scape_items.json has no item {item_id!r}")


def item_size(item_id):
    """An item's base size in cm, (depth, width, height), from Data/scape_items.json: the game
    stretches the unit box to it, so a mesh authored in cm is put into the box by dividing by it."""
    size = item_data(item_id)["base_size_cm"]
    return size["depth"], size["width"], size["height"]


def cm_to_unit(point, size):
    """A point in cm (X depth, Y width, Z up from the item's base, centred) to the unit box."""
    depth, width, height = size
    return Vector((point[0] / depth, point[1] / width, point[2] / height - 0.5))


# --- Mesh building ---------------------------------------------------------------------------

class Builder:
    """A bmesh in item space with a per-vertex colour (linear RGB, roughness in alpha) and, for
    plants, a per-vertex sway (the "Sway" UV channel), for fish where it is along the fish (the
    "Bend" channel)."""

    def __init__(self, shape, second_uv="Sway"):
        self.shape = shape
        self.bm = bmesh.new()
        self.color = self.bm.verts.layers.float_color.new("Col")
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        # Per vertex: the U of the second UV channel (its V is 0), named second_uv.
        self.second_uv = second_uv
        self.sway = {}

    def set_color(self, vert, rgb, roughness):
        alpha = clamp((roughness - ROUGHNESS_MIN) / (ROUGHNESS_MAX - ROUGHNESS_MIN), 0.0, 1.0)
        vert[self.color] = (clamp(rgb[0], 0.0, 1.0), clamp(rgb[1], 0.0, 1.0), clamp(rgb[2], 0.0, 1.0), alpha)

    def set_sway(self, vert, weight):
        """How far this vertex sways, 0..1 (a mesh with any sway gets the "Sway" UV channel)."""
        self.sway[vert] = clamp(weight, 0.0, 1.0)

    def set_bend(self, vert, u):
        """Where along the fish this vertex is, 0 (snout) .. 1 (tail's tip): the "Bend" channel."""
        self.sway[vert] = clamp(u, 0.0, 1.0)

    def normals(self):
        self.bm.normal_update()

    def cavity(self, smooth_passes=2):
        """Per vertex: how concave the surface is there, about -1 (ridge) .. 1 (pit), smoothed."""
        self.bm.normal_update()
        values = {}
        for vert in self.bm.verts:
            total = 0.0
            count = 0
            for edge in vert.link_edges:
                other = edge.other_vert(vert)
                delta = other.co - vert.co
                length = delta.length
                if length > 1e-9:
                    total += vert.normal.dot(delta) / length
                    count += 1
            values[vert] = total / count if count else 0.0
        for _ in range(smooth_passes):
            smoothed = {}
            for vert in self.bm.verts:
                neighbours = [values[edge.other_vert(vert)] for edge in vert.link_edges]
                smoothed[vert] = (values[vert] + sum(neighbours)) / (1 + len(neighbours)) if neighbours else values[vert]
            values = smoothed
        spread = max((abs(v) for v in values.values()), default=1.0) or 1.0
        return {vert: value / spread for vert, value in values.items()}

    def project_uvs(self, mode):
        """A simple projection, so the mesh has a UV channel for later textures."""
        for face in self.bm.faces:
            for loop in face.loops:
                p = loop.vert.co
                if mode == "sphere":
                    u = math.atan2(p.y, p.x) / (2.0 * math.pi) + 0.5
                    v = p.z + 0.5
                elif mode == "cylinder_y":
                    u = math.atan2(p.z, p.x) / (2.0 * math.pi) + 0.5
                    v = p.y + 0.5
                elif mode == "side":
                    u = p.x + 0.5
                    v = p.z + 0.5
                else:  # top-down
                    u = p.x + 0.5
                    v = p.y + 0.5
                loop[self.uv].uv = (u, v)

    def check_outward(self, name):
        """The faces must face outward: the mesh's signed volume (in item space) is positive."""
        volume = 0.0
        for face in self.bm.faces:
            corners = [loop.vert.co for loop in face.loops]
            for k in range(1, len(corners) - 1):
                volume += corners[0].dot(corners[k].cross(corners[k + 1])) / 6.0
        if volume <= 0.0:
            raise ArtError(f"{name}: its faces face inward (signed volume {volume:.5f})")
        return volume

    def check_envelope(self, name):
        worst = 0.0
        for vert in self.bm.verts:
            worst = max(worst, envelope_excess(vert.co, self.shape))
        if worst > ENVELOPE_TOLERANCE:
            raise ArtError(f"{name}: a vertex lies {worst:.4f} outside its '{self.shape}' envelope")
        return worst

    def to_object(self, name, sharp_angle=None):
        """The finished mesh, converted to Blender's axes, as a new object in the scene.

        sharp_angle (degrees): edges between faces turned more than this are hard (a slab's rims);
        None keeps every edge smooth.
        """
        self.bm.normal_update()
        # Item space to Blender's axes. Both maps are mirrors (determinant -1: Blender's Y is
        # Unreal's -Y; for 'lying', after the game's roll, which is a rotation), which turn the faces
        # inside out: flip them back, so they face outward in Blender as they did in item space.
        if self.sway:
            sway_layer = self.bm.loops.layers.uv.new(self.second_uv)
            for face in self.bm.faces:
                for loop in face.loops:
                    loop[sway_layer].uv = (self.sway.get(loop.vert, 0.0), 0.0)
        for vert in self.bm.verts:
            vert.co = item_to_blender(vert.co, self.shape)
        bmesh.ops.reverse_faces(self.bm, faces=list(self.bm.faces), flip_multires=False)
        self.bm.normal_update()
        mesh = bpy.data.meshes.new(name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        for polygon in mesh.polygons:
            polygon.use_smooth = True
        if sharp_angle is not None:
            mesh.set_sharp_from_angle(angle=math.radians(sharp_angle))
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


def fill_tube(builder, rings, closed_start=True, closed_end=True):
    """Faces between rings of vertices (equal counts), and caps at the ends, all facing outward.

    Which way a ring's faces turn depends on the handedness of the frame the rings were swept in,
    so the tube checks its sides against the rings' centres and turns every face round if they
    face in.
    """
    bm = builder.bm
    faces = []
    sides = []
    for ring_a, ring_b in zip(rings, rings[1:]):
        count = len(ring_a)
        center = Vector((0.0, 0.0, 0.0))
        for vert in ring_a:
            center += vert.co
        center /= count
        for i in range(count):
            j = (i + 1) % count
            face = bm.faces.new((ring_a[i], ring_a[j], ring_b[j], ring_b[i]))
            faces.append(face)
            sides.append((face, center))
    caps = []
    if closed_start:
        caps.append((rings[0], True))
    if closed_end:
        caps.append((rings[-1], False))
    for ring, reverse in caps:
        center = Vector((0.0, 0.0, 0.0))
        for vert in ring:
            center += vert.co
        center /= len(ring)
        hub = bm.verts.new(center)
        count = len(ring)
        for i in range(count):
            j = (i + 1) % count
            faces.append(bm.faces.new((hub, ring[j], ring[i]) if reverse else (hub, ring[i], ring[j])))
    outward = 0.0
    for face, center in sides:
        face.normal_update()
        outward += face.normal.dot(face.calc_center_median() - center) * face.calc_area()
    if outward < 0.0:
        bmesh.ops.reverse_faces(bm, faces=faces, flip_multires=False)
    return bm


# --- Export ----------------------------------------------------------------------------------

def fbx_settings_text():
    """FBX_SETTINGS as stable text (its sets sorted), for the geometry hash."""
    return repr(sorted((key, sorted(value) if isinstance(value, set) else value) for key, value in FBX_SETTINGS.items()))


def geometry_hash(obj):
    """A hash of what the FBX carries: positions, faces, colours, UVs and what sets its normals
    (the sharp edges and faces, and the export settings); not the file's time."""
    mesh = obj.data
    digest = hashlib.sha256()
    for vert in mesh.vertices:
        digest.update(struct.pack("<3f", *vert.co))
    for polygon in mesh.polygons:
        digest.update(struct.pack(f"<{len(polygon.vertices)}i", *polygon.vertices))
    if mesh.color_attributes:
        for value in mesh.color_attributes[0].data:
            digest.update(struct.pack("<4f", *value.color))
    if mesh.uv_layers:
        for value in mesh.uv_layers[0].data:
            digest.update(struct.pack("<2f", *value.uv))
    # Further UV channels (a plant's "Sway") by name and value; a mesh with one hashes as before.
    for layer in list(mesh.uv_layers)[1:]:
        digest.update(layer.name.encode("utf-8"))
        for value in layer.data:
            digest.update(struct.pack("<2f", *value.uv))
    for attribute_name in ("sharp_edge", "sharp_face"):
        digest.update(attribute_name.encode("ascii"))
        attribute = mesh.attributes.get(attribute_name)
        if attribute is not None:
            digest.update(bytes(1 if value.value else 0 for value in attribute.data))
    digest.update(fbx_settings_text().encode("ascii"))
    digest.update(struct.pack("<i", GENERATOR_VERSION))
    return digest.hexdigest()


def write_record(json_path, record):
    with open(json_path, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(record, handle, indent=2)
        handle.write("\n")


def export(obj, folder, shape, extra=None):
    """Writes <folder>/<name>.fbx and .json unless the geometry is unchanged, and only the .json when
    the geometry is unchanged but the record is not (a mesh given to another item). Returns
    'written', 'record updated' or 'unchanged'."""
    os.makedirs(folder, exist_ok=True)
    name = obj.name
    fbx_path = os.path.join(folder, name + ".fbx")
    json_path = os.path.join(folder, name + ".json")
    digest = geometry_hash(obj)
    mesh = obj.data
    triangles = sum(len(polygon.vertices) - 2 for polygon in mesh.polygons)
    corners = [blender_to_item(vert.co, shape) for vert in mesh.vertices]
    bounds_min = [min(p[i] for p in corners) * 100.0 for i in range(3)]
    bounds_max = [max(p[i] for p in corners) * 100.0 for i in range(3)]
    record = {
        "name": name,
        "shape": shape,
        "generator_version": GENERATOR_VERSION,
        "geometry_sha256": digest,
        "vertices": len(mesh.vertices),
        "triangles": triangles,
        "item_bounds_cm": {"min": [round(v, 3) for v in bounds_min], "max": [round(v, 3) for v in bounds_max]},
    }
    if extra:
        record.update(extra)
    if os.path.exists(fbx_path) and os.path.exists(json_path):
        try:
            with open(json_path, encoding="utf-8") as handle:
                old_record = json.load(handle)
        except (OSError, ValueError):
            old_record = None
        if isinstance(old_record, dict) and old_record.get("geometry_sha256") == digest:
            if old_record == record:
                return "unchanged"
            write_record(json_path, record)
            return "record updated"
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=fbx_path, **FBX_SETTINGS)
    write_record(json_path, record)
    return "written"


def save_blend(path):
    if path:
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path), check_existing=False, compress=True)
