"""Make AQUARIA's plant meshes (M38): Java fern, Vallisneria, a dwarf carpet and Amazon sword.

Run headless through Scripts/RunBlender.ps1:
    powershell -ExecutionPolicy Bypass -File Scripts/RunBlender.ps1 -Script Scripts/Art/Blender/MakePlants.py
It writes Art/Export/Scape/<name>.fbx and .json beside the hardscape (all are aquascape items) and
Saved/Art/MakePlants.blend to look at (-Out, -Blend and -Only change them).

Each plant is authored in centimetres from its item's size in Data/scape_items.json and put into the
item's unit box (aquaria_art.cm_to_unit), inside the item's placeholder shape: each leaf is fitted
into it by leaning it less (and, if that is not enough, by shortening it), so it keeps its width.
The game's swim obstacles and placement checks are measured from those shapes, so the art changes
nothing the simulation or a save knows. A plant grows by the game stretching it upward
(AquariaScapePlacement::GetGrowthHeightFactor).

Leaves are thin strips, three or five vertices across, folded along the midrib; the plant material
draws them from both sides (Scripts/Editor/ImportArt.py). Each vertex's sway is 0 at the roots and
grows toward the tips (aquaria_art.Builder.set_sway): the material moves it in a slow current. The
sway takes a leaf a little outside the item's shape, never through the glass: a leaf's sway is
scaled down until no vertex of it could come nearer the glass than art.GLASS_GAP_CM, at the item's
smallest scale, wherever the item stands (Plant.limit_sway).

Every look is a seed and a few numbers below. Logs "[AQUARIA] MakePlants OK" when every mesh was
made and checked.
"""

import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aquaria_art as art  # noqa: E402  (after the path is set)

# Kept clear of the envelope, in unit-box units (a leaf's fold and the export's rounding stay inside).
MARGIN = 0.006
# The record's material: ImportArt.py draws these meshes with M_AquariaPlant.
MATERIAL = "plant"
GOLDEN_ANGLE = math.pi * (3.0 - math.sqrt(5.0))


# --- Leaves ----------------------------------------------------------------------------------

def frames(spine, side0, twist):
    """(tangent, side, normal) at each spine point: side0 carried along the spine, kept square to
    it, and turned about it by twist x t."""
    count = len(spine)
    tangents = []
    for i in range(count):
        tangent = spine[min(i + 1, count - 1)] - spine[max(i - 1, 0)]
        tangents.append(tangent.normalized())
    result = []
    side = side0.copy()
    for i, tangent in enumerate(tangents):
        side = side - tangent * side.dot(tangent)
        if side.length < 1e-6:
            side = tangent.orthogonal()
        side.normalize()
        t = i / (count - 1)
        turned = Matrix.Rotation(twist * t, 3, tangent) @ side
        result.append((tangent, turned, tangent.cross(turned).normalized()))
    return result


def leaf_rows(spine, side0, widths, across, fold=0.0, curl=0.0, twist=0.0, wave=None):
    """A leaf's points, row by row along the spine: (point cm, u across -1..1, t along 0..1). A row
    of width 0 is the tip: one point."""
    rows = []
    last = len(spine) - 1
    for i, (center, (_tangent, side, normal), width) in enumerate(zip(spine, frames(spine, side0, twist), widths)):
        t = i / last
        if width <= 0.0:
            rows.append([(center.copy(), 0.0, t)])
            continue
        row = []
        for j in range(across):
            u = j / (across - 1) * 2.0 - 1.0
            lift = fold * width * (1.0 - abs(u)) - curl * width * u * u
            if wave:
                amplitude, frequency, phase = wave
                lift += amplitude * width * abs(u) * math.sin(frequency * math.pi * t + (phase if u > 0.0 else phase + 1.7))
            row.append((center + side * (u * width * 0.5) + normal * lift, u, t))
        rows.append(row)
    return rows


def room(point, shape):
    """How far a unit-box point lies inside its shape's envelope, sideways (negative: outside)."""
    x, y, z = point
    if z < -0.5 or z > 0.5 - MARGIN:
        return -1.0
    if shape == "upright":
        return 0.5 - math.hypot(x, y)
    if shape == "cone":
        return (0.5 - z) * 0.5 - math.hypot(x, y)
    return 0.5 - max(abs(x), abs(y))  # block


def fits(rows, size, shape):
    return all(room(art.cm_to_unit(point, size), shape) >= MARGIN for row in rows for point, _u, _t in row)


def fitted(make, size, shape, what):
    """make(lean, length) for the largest lean (0..1) that fits; shorter if upright does not fit."""
    for length in (1.0, 0.9, 0.8, 0.7, 0.6, 0.5, 0.4):
        if fits(make(1.0, length), size, shape):
            return make(1.0, length)
        if not fits(make(0.0, length), size, shape):
            continue
        low, high = 0.0, 1.0
        for _ in range(16):
            middle = (low + high) * 0.5
            if fits(make(middle, length), size, shape):
                low = middle
            else:
                high = middle
        return make(low, length)
    raise art.ArtError(f"{what} does not fit its '{shape}' envelope even upright and at 40% of its length")


class Plant:
    """A Builder with the plant's size, and its leaves' UVs (U across the leaf, V along it)."""

    def __init__(self, item_id, shape):
        self.size = art.item_size(item_id)
        self.min_scale = float(art.item_data(item_id)["min_scale"])
        self.shape = shape
        self.builder = art.Builder(shape)
        self.uvs = {}
        # The share of its sway each leaf kept (limit_sway), for the log.
        self.sway_kept = []

    def glass_room_cm(self, point):
        """How far a point (cm, at scale 1) lies inside the item's footprint, sideways, at the
        item's smallest scale. The placement rules keep the footprint (the shape's widest outline:
        a cone's base) art.GLASS_CLEARANCE_CM from the glass, whichever way the item is turned, so
        this plus the clearance is the least distance from the point to the glass."""
        depth, width, _height = self.size
        if self.shape == "block":
            room = min(depth * 0.5 - abs(point[0]), width * 0.5 - abs(point[1]))
        else:
            room = min(depth, width) * 0.5 - math.hypot(point[0], point[1])
        return room * self.min_scale

    def limit_sway(self, points, weights):
        """A leaf's sway weights, scaled down together (so the leaf keeps its shape of motion) until
        no vertex could sway nearer the glass than art.GLASS_GAP_CM."""
        keep = 1.0
        for point, weight in zip(points, weights):
            if weight > 0.0:
                allowed = self.glass_room_cm(point) + art.GLASS_CLEARANCE_CM - art.GLASS_GAP_CM
                keep = min(keep, max(0.0, allowed) / (weight * art.SWAY_REACH_CM))
        self.sway_kept.append(keep)
        return [weight * keep for weight in weights]

    def add(self, rows, color, sway):
        """Adds a leaf (leaf_rows): color(t, u) -> (rgb, roughness), sway(t, point) -> 0..1."""
        bm = self.builder.bm
        flat = [(point, u, t) for row in rows for point, u, t in row]
        weights = iter(self.limit_sway([point for point, _u, _t in flat], [sway(t, point) for point, _u, t in flat]))
        verts = []
        for row in rows:
            row_verts = []
            for point, u, t in row:
                vert = bm.verts.new(art.cm_to_unit(point, self.size))
                rgb, roughness = color(t, u)
                self.builder.set_color(vert, rgb, roughness)
                self.builder.set_sway(vert, next(weights))
                self.uvs[vert] = ((u + 1.0) * 0.5, t)
                row_verts.append(vert)
            verts.append(row_verts)
        for row_a, row_b in zip(verts, verts[1:]):
            if len(row_b) == 1:
                for j in range(len(row_a) - 1):
                    bm.faces.new((row_a[j], row_a[j + 1], row_b[0]))
            else:
                for j in range(len(row_a) - 1):
                    bm.faces.new((row_a[j], row_a[j + 1], row_b[j + 1], row_b[j]))

    def finish(self):
        for face in self.builder.bm.faces:
            for loop in face.loops:
                loop[self.builder.uv].uv = self.uvs.get(loop.vert, (0.0, 0.0))
        self.builder.sway_kept = self.sway_kept
        return self.builder


def lean_direction(angle):
    return Vector((math.cos(angle), math.sin(angle), 0.0))


def bent_spine(base, azimuth, length, segments, lean_of_t):
    """A spine from base: each step of length/segments leans lean_of_t(t) (radians from upright)
    toward azimuth."""
    out = lean_direction(azimuth)
    points = [base.copy()]
    step = length / segments
    for i in range(segments):
        t = (i + 0.5) / segments
        lean = lean_of_t(t)
        points.append(points[-1] + (out * math.sin(lean) + Vector((0.0, 0.0, 1.0)) * math.cos(lean)) * step)
    return points


# --- Vallisneria (scape.vallisneria: upright, 4 x 4 x 30 cm) ------------------------------------

VALLISNERIA = [
    # name, seed, leaves
    ("SM_Plant_Vallisneria_01", 401, 16),
    ("SM_Plant_Vallisneria_02", 419, 13),
]


def vallisneria(name, seed, leaves):
    plant = Plant("scape.vallisneria", "upright")
    depth, width, height = plant.size
    radius = min(depth, width) * 0.5
    rng = random.Random(seed)
    off = art.seed_offset(seed)
    segments = 24
    for k in range(leaves):
        azimuth = rng.uniform(0.0, 2.0 * math.pi)
        base = lean_direction(azimuth) * rng.uniform(0.0, 0.3 * radius) + Vector((0.0, 0.0, 0.05))
        length = height * rng.uniform(0.6, 0.97)
        reach_way = azimuth + rng.uniform(-0.8, 0.8)
        reach = rng.uniform(0.35, 1.0) * radius
        bend = rng.uniform(1.3, 2.3)
        wobble = rng.uniform(0.08, 0.25) * radius
        wobble_turns = rng.uniform(1.0, 2.4)
        wobble_phase = rng.uniform(0.0, 2.0 * math.pi)
        twist = rng.uniform(-1.3, 1.3) * math.pi
        leaf_width = rng.uniform(0.42, 0.68)
        tone = rng.uniform(0.8, 1.15)
        age = rng.uniform(0.0, 1.0)
        out = lean_direction(reach_way)
        across_way = Vector((-out.y, out.x, 0.0))

        def make(lean, shorten, base=base, length=length, out=out, across_way=across_way, reach=reach, bend=bend,
                 wobble=wobble, wobble_turns=wobble_turns, wobble_phase=wobble_phase, twist=twist, leaf_width=leaf_width):
            spine = []
            for i in range(segments + 1):
                t = i / segments
                lateral = reach * t ** bend * lean
                sideways = wobble * math.sin(wobble_turns * math.pi * t + wobble_phase) * t * lean
                spine.append(base + out * lateral + across_way * sideways + Vector((0.0, 0.0, length * shorten * t)))
            widths = [leaf_width * (1.0 - 0.2 * (i / segments)) * min(1.0, (1.0 - i / segments) / 0.06) for i in range(segments + 1)]
            return leaf_rows(spine, across_way, widths, 3, fold=0.06, twist=twist)

        rows = fitted(make, plant.size, "upright", f"{name} leaf {k}")

        def color(t, u, k=k, tone=tone, age=age):
            n = art.fbm01(Vector((k * 3.1, t * 5.0, 0.4)) + off, 2)
            green = art.mix(art.scale_color((0.12, 0.34, 0.065), tone), (0.27, 0.45, 0.09), 0.35 * n)
            green = art.mix((0.50, 0.57, 0.33), green, art.smoothstep(0.0, 0.09, t))
            green = art.mix(green, (0.33, 0.37, 0.11), 0.45 * age * art.smoothstep(0.78, 1.0, t))
            if abs(u) < 0.5:
                green = art.scale_color(green, 1.12)
            return green, 0.46 + 0.08 * n

        tip_height = max(point.z for row in rows for point, _u, _t in row)
        plant.add(rows, color, lambda t, p, reach_share=tip_height / height: t ** 1.4 * reach_share)
    return plant.finish()


# --- Amazon sword (scape.amazon_sword: upright, 12 x 12 x 28 cm) -------------------------------

AMAZON_SWORD = [
    ("SM_Plant_AmazonSword_01", 501, 15),
    ("SM_Plant_AmazonSword_02", 523, 12),
]


def amazon_sword(name, seed, leaves):
    plant = Plant("scape.amazon_sword", "upright")
    depth, width, height = plant.size
    rng = random.Random(seed)
    off = art.seed_offset(seed)
    segments = 20
    for k in range(leaves):
        age = k / max(1, leaves - 1)  # 0: the young leaves at the heart, 1: the old outer ones
        azimuth = k * GOLDEN_ANGLE + rng.uniform(-0.25, 0.25)
        length = height * art.lerp(0.95, 0.6, age) * rng.uniform(0.9, 1.0)
        stalk = rng.uniform(0.28, 0.38)
        blade_width = rng.uniform(2.4, 3.4) * art.lerp(0.75, 1.0, age)
        start = math.radians(art.lerp(5.0, 38.0, age) + rng.uniform(-3.0, 3.0))
        droop = math.radians(art.lerp(6.0, 50.0, age) + rng.uniform(-5.0, 5.0))
        twist = rng.uniform(-0.25, 0.25)
        tone = rng.uniform(0.88, 1.1)
        base = lean_direction(azimuth) * 0.35 + Vector((0.0, 0.0, 0.1))
        across_way = Vector((-math.sin(azimuth), math.cos(azimuth), 0.0))

        def widths_for(count, stalk=stalk, blade_width=blade_width):
            values = []
            for i in range(count + 1):
                t = i / count
                if t <= stalk:
                    values.append(0.32)
                    continue
                blade = (t - stalk) / (1.0 - stalk)
                shape = math.sin(math.pi * min(1.0, blade) ** 0.78) ** 0.85 if blade < 1.0 else 0.0
                values.append(max(0.32 * (1.0 - blade) if blade < 0.25 else 0.0, blade_width * shape))
            return values

        def make(lean, shorten, base=base, azimuth=azimuth, length=length, start=start, droop=droop, twist=twist, across_way=across_way):
            spine = bent_spine(base, azimuth, length * shorten, segments, lambda t: (start + droop * t ** 1.5) * lean)
            return leaf_rows(spine, across_way, widths_for(segments), 5, fold=0.1, curl=0.07, twist=twist)

        rows = fitted(make, plant.size, "upright", f"{name} leaf {k}")

        def color(t, u, k=k, age=age, tone=tone, stalk=stalk):
            n = art.fbm01(Vector((k * 2.3, t * 4.0, u * 0.7)) + off, 3)
            young = (0.25, 0.50, 0.10)
            mature = art.scale_color((0.10, 0.32, 0.06), tone)
            old = (0.08, 0.22, 0.05)
            green = art.mix(young, mature, art.smoothstep(0.0, 0.5, age))
            green = art.mix(green, old, art.smoothstep(0.6, 1.0, age) * 0.7)
            green = art.mix(green, art.scale_color(green, 1.25), 0.4 * n)
            if t <= stalk:
                green = art.mix(green, (0.30, 0.44, 0.17), 0.6)
            elif abs(u) < 0.25:
                green = art.mix(green, (0.36, 0.55, 0.20), 0.55)  # the midrib
            elif abs(u) > 0.75:
                green = art.scale_color(green, 0.85)
            return green, 0.40 + 0.10 * n

        tip_height = max(point.z for row in rows for point, _u, _t in row)
        plant.add(rows, color, lambda t, p, share=0.4 + 0.6 * tip_height / height: t ** 1.3 * share)
    return plant.finish()


# --- Java fern (scape.java_fern: cone, 12 x 12 x 15 cm) ----------------------------------------

JAVA_FERN = [
    ("SM_Plant_JavaFern_01", 601, 13),
    ("SM_Plant_JavaFern_02", 617, 11),
]


def rhizome(plant, rng, off, half_length):
    """The creeping stem the fronds grow from: a short brown tube along the item's width."""
    builder = plant.builder
    rings = []
    around = 8
    along = 14
    radius = 0.42
    for i in range(along + 1):
        t = i / along
        y = art.lerp(-half_length, half_length, t)
        center = Vector((0.25 * math.sin(t * 5.0 + rng.uniform(0.0, 0.2)), y, 0.55 + 0.12 * math.sin(t * 3.0)))
        ring = []
        for j in range(around):
            angle = j / around * 2.0 * math.pi
            r = radius * (1.0 - 0.35 * art.smoothstep(0.85, 1.0, abs(t * 2.0 - 1.0)))
            point = center + Vector((math.cos(angle) * r, 0.0, math.sin(angle) * r))
            vert = builder.bm.verts.new(art.cm_to_unit(point, plant.size))
            n = art.fbm01(point * 1.7 + off, 2)
            builder.set_color(vert, art.mix((0.16, 0.10, 0.045), (0.07, 0.05, 0.03), n), 0.8)
            plant.uvs[vert] = (j / around, t)
            ring.append(vert)
        rings.append(ring)
    art.fill_tube(builder, rings, closed_start=True, closed_end=True)


def java_fern(name, seed, leaves):
    plant = Plant("scape.java_fern", "cone")
    depth, width, height = plant.size
    rng = random.Random(seed)
    off = art.seed_offset(seed)
    half_length = 0.27 * width
    rhizome(plant, rng, off, half_length)
    segments = 16
    for k in range(leaves):
        along = art.lerp(-0.85, 0.85, k / max(1, leaves - 1)) + rng.uniform(-0.1, 0.1)
        base = Vector((rng.uniform(-0.2, 0.2), along * half_length, 0.75))
        out = Vector((rng.uniform(-1.0, 1.0), along * 1.2 + rng.uniform(-0.5, 0.5), 0.0))
        azimuth = math.atan2(out.y, out.x)
        young = rng.random() < 0.25
        length = rng.uniform(7.5, 13.0) * (1.0 - 0.3 * abs(along)) * (0.6 if young else 1.0)
        blade_width = rng.uniform(1.5, 2.3) * (0.8 if young else 1.0)
        start = math.radians(rng.uniform(12.0, 40.0))
        droop = math.radians(rng.uniform(5.0, 25.0))
        wave = (0.14, rng.uniform(6.0, 9.0), rng.uniform(0.0, 3.0))
        twist = rng.uniform(-0.4, 0.4)
        tone = rng.uniform(0.85, 1.15)
        across_way = Vector((-math.sin(azimuth), math.cos(azimuth), 0.0))

        def widths_for(count, blade_width=blade_width):
            values = []
            for i in range(count + 1):
                t = i / count
                if t < 0.1:
                    values.append(0.22)
                    continue
                blade = (t - 0.1) / 0.9
                values.append(blade_width * math.sin(math.pi * min(1.0, blade) ** 0.68) ** 0.9 if blade < 1.0 else 0.0)
            return values

        def make(lean, shorten, base=base, azimuth=azimuth, length=length, start=start, droop=droop, wave=wave, twist=twist, across_way=across_way):
            spine = bent_spine(base, azimuth, length * shorten, segments, lambda t: (start + droop * t) * lean)
            return leaf_rows(spine, across_way, widths_for(segments), 5, fold=0.12, curl=-0.03, twist=twist, wave=wave)

        rows = fitted(make, plant.size, "cone", f"{name} frond {k}")

        def color(t, u, k=k, young=young, tone=tone):
            n = art.fbm01(Vector((k * 1.7, t * 6.0, u)) + off, 3)
            green = art.scale_color((0.05, 0.16, 0.035), tone) if not young else (0.15, 0.34, 0.07)
            green = art.mix(green, art.scale_color(green, 1.45), 0.45 * n)
            if t < 0.1:
                green = art.mix(green, (0.12, 0.13, 0.05), 0.5)
            elif abs(u) < 0.25:
                green = art.mix(green, (0.13, 0.30, 0.08), 0.6)  # the midrib
            return green, 0.38 + 0.08 * n

        plant.add(rows, color, lambda t, p: 0.55 * t ** 1.4)
    return plant.finish()


# --- Dwarf carpet (scape.dwarf_carpet: block, 20 x 20 x 2 cm) ----------------------------------

CARPET = [
    ("SM_Plant_Carpet_01", 701, 0.56),
    ("SM_Plant_Carpet_02", 709, 0.6),
]


def carpet_cover(x, y, half_x, half_y, off):
    """How far inside the patch's outline a point is: 1 at its middle, 0 on the outline, below 0
    outside. The outline is a rounded square whose edge wanders with noise, so a patch reads as
    grown, not as a square tile."""
    r = ((abs(x) / half_x) ** 2.6 + (abs(y) / half_y) ** 2.6) ** (1.0 / 2.6)
    edge = 0.9 + 0.6 * (art.fbm01(Vector((x, y, 7.0)) * 0.16 + off, 3) - 0.5)
    return 1.0 - r / edge


def carpet(name, seed, spacing):
    plant = Plant("scape.dwarf_carpet", "block")
    depth, width, height = plant.size
    rng = random.Random(seed)
    off = art.seed_offset(seed)
    half_x = depth * 0.5
    half_y = width * 0.5
    columns = int(depth / spacing)
    rows_count = int(width / spacing)
    for ix in range(columns):
        for iy in range(rows_count):
            x = -half_x + (ix + 0.5) * spacing + rng.uniform(-0.35, 0.35) * spacing
            y = -half_y + (iy + 0.5) * spacing + rng.uniform(-0.35, 0.35) * spacing
            # Thinner and smaller toward the outline; now and then a runner's plantlet past it.
            cover = carpet_cover(x, y, half_x, half_y, off)
            if rng.random() > art.smoothstep(-0.14, 0.12, cover):
                continue
            grown = art.lerp(0.4, 1.0, art.smoothstep(-0.1, 0.3, cover)) * art.lerp(0.75, 1.0, art.fbm01(Vector((x, y, 0.0)) * 0.25 + off, 2))
            tint = art.fbm01(Vector((x, y, 3.0)) * 0.18 + off, 3)
            for leaf in range(rng.choice((3, 4, 4, 5))):
                azimuth = rng.uniform(0.0, 2.0 * math.pi)
                rise = math.radians(rng.uniform(30.0, 70.0))
                length = rng.uniform(0.55, 1.0) * grown
                leaf_width = rng.uniform(0.38, 0.55) * grown
                base_z = rng.uniform(0.05, 0.35)
                way = lean_direction(azimuth)
                reach = way * (length * math.cos(rise))
                tip_z = min(height - 0.1, base_z + length * math.sin(rise))
                base = Vector((x, y, base_z))
                tip = Vector((x + reach.x, y + reach.y, tip_z))
                # Inside the box (and clear of its edge) whatever the jitter.
                limit_x = half_x - 0.15
                limit_y = half_y - 0.15
                shift = Vector((max(0.0, abs(tip.x) - limit_x) * (1.0 if tip.x < 0 else -1.0), max(0.0, abs(tip.y) - limit_y) * (1.0 if tip.y < 0 else -1.0), 0.0))
                base += shift
                tip += shift
                middle = base.lerp(tip, 0.45) + Vector((0.0, 0.0, 0.08))
                across_way = Vector((-way.y, way.x, 0.0)) * (leaf_width * 0.5)
                rows = [
                    [(base, 0.0, 0.0)],
                    [(middle - across_way, -1.0, 0.45), (middle + across_way, 1.0, 0.45)],
                    [(tip, 0.0, 1.0)],
                ]
                if not fits(rows, plant.size, "block"):
                    continue

                def color(t, u, tint=tint):
                    green = art.mix((0.13, 0.38, 0.06), (0.30, 0.55, 0.12), tint)
                    return art.mix((0.05, 0.16, 0.035), green, art.smoothstep(0.0, 0.5, t)), 0.52

                add_small_leaf(plant, rows, color, tip_z / height)
    return plant.finish()


def add_small_leaf(plant, rows, color, tip_share):
    """A carpet leaf: base, two sides and the tip, as two triangles."""
    bm = plant.builder.bm
    (base, _ub, _tb), = rows[0]
    (left, _ul, tl), (right, _ur, _tr) = rows[1]
    (tip, _ut, _tt), = rows[2]
    corners = ((base, 0.0, 0.0), (left, -1.0, tl), (right, 1.0, tl), (tip, 0.0, 1.0))
    weights = plant.limit_sway([point for point, _u, _t in corners], [0.3 * tip_share * t for _point, _u, t in corners])
    verts = []
    for (point, u, t), weight in zip(corners, weights):
        vert = bm.verts.new(art.cm_to_unit(point, plant.size))
        rgb, roughness = color(t, u)
        plant.builder.set_color(vert, rgb, roughness)
        plant.builder.set_sway(vert, weight)
        plant.uvs[vert] = ((u + 1.0) * 0.5, t)
        verts.append(vert)
    bm.faces.new((verts[0], verts[2], verts[3]))
    bm.faces.new((verts[0], verts[3], verts[1]))


# --- Main ----------------------------------------------------------------------------------

def jobs():
    for name, seed, leaves in VALLISNERIA:
        yield name, "scape.vallisneria", (lambda n=name, s=seed, c=leaves: vallisneria(n, s, c))
    for name, seed, leaves in AMAZON_SWORD:
        yield name, "scape.amazon_sword", (lambda n=name, s=seed, c=leaves: amazon_sword(n, s, c))
    for name, seed, leaves in JAVA_FERN:
        yield name, "scape.java_fern", (lambda n=name, s=seed, c=leaves: java_fern(n, s, c))
    for name, seed, spacing in CARPET:
        yield name, "scape.dwarf_carpet", (lambda n=name, s=seed, g=spacing: carpet(n, s, g))


def main():
    options = art.arguments(os.path.join("Art", "Export", "Scape"), "MakePlants")
    art.reset_scene()
    made = []
    for name, item, build in jobs():
        if options["only"] and name not in options["only"]:
            continue
        builder = build()
        worst = builder.check_envelope(name)
        shape = builder.shape
        obj = builder.to_object(name)
        result = art.export(obj, options["out"], shape, {"item": item, "material": MATERIAL, "sway_reach_cm": art.SWAY_REACH_CM,
                                                         "glass_clearance_cm": art.GLASS_CLEARANCE_CM, "glass_gap_cm": art.GLASS_GAP_CM})
        triangles = sum(len(p.vertices) - 2 for p in obj.data.polygons)
        kept = sorted(builder.sway_kept)
        print(f"[AQUARIA] {name}: {result}; {len(obj.data.vertices)} vertices, {triangles} triangles; "
              f"inside its '{shape}' envelope" + (f" (to {worst:.4f})" if worst > 0.0 else "")
              + f"; its leaves keep {kept[0]:.2f}..{kept[-1]:.2f} of their sway (median {kept[len(kept) // 2]:.2f}) by the glass")
        made.append(name)
    if options["only"]:
        missing = options["only"] - set(made)
        if missing:
            raise art.ArtError(f"no such mesh: {', '.join(sorted(missing))}")
    for index, name in enumerate(made):
        bpy.data.objects[name].location.x = index * 1.3
    art.save_blend(options["blend"])
    print(f"[AQUARIA] MakePlants OK: {len(made)} meshes")


try:
    main()
except Exception as error:  # pylint: disable=broad-except
    print(f"[AQUARIA] MakePlants FAILED: {error}")
    import traceback
    traceback.print_exc()
    sys.exit(1)
