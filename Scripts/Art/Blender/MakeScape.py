"""Make AQUARIA's hardscape meshes (M37): river stones, lava rocks, slate slabs and branch driftwood.

Run headless through Scripts/RunBlender.ps1:
    powershell -ExecutionPolicy Bypass -File Scripts/RunBlender.ps1 -Script Scripts/Art/Blender/MakeScape.py
It writes Art/Export/Scape/<name>.fbx and .json, and Saved/Art/MakeScape.blend to look at (--out and
--blend change them; --only SM_Rock_River_01,... makes only those). Each mesh fills its item's placeholder shape (aquaria_art.py explains the unit box
and the axes) and never leaves it: the game's swim obstacles and placement checks are measured from
those shapes, so a mesh inside them changes nothing the simulation or a save knows.

Every look is a seed and a few numbers below: change them and run again; meshes whose geometry did
not change keep their files. Logs "[AQUARIA] MakeScape OK" when every mesh was made and checked.
"""

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aquaria_art as art  # noqa: E402  (after the path is set)


# --- River stones (scape.river_stone: rounded, 10 x 10 x 8.5 cm) -------------------------------

RIVER_STONES = [
    # name, seed, squash (x, y, z), base colour, vein
    ("SM_Rock_River_01", 11, (1.00, 0.78, 0.74), (0.20, 0.19, 0.175), False),
    ("SM_Rock_River_02", 23, (0.76, 1.00, 0.70), (0.25, 0.185, 0.12), False),
    ("SM_Rock_River_03", 37, (1.00, 0.90, 0.84), (0.14, 0.15, 0.16), True),
]


def river_stone(name, seed, squash, base, vein):
    b = art.Builder("rounded")
    bmesh.ops.create_icosphere(b.bm, subdivisions=5, radius=0.5)
    off = art.seed_offset(seed)
    rng = random.Random(seed)
    for vert in b.bm.verts:
        d = vert.co.normalized()
        lump = art.fbm01(d * 1.1 + off, 3)
        dent = art.fbm01(d * 3.4 + off * 1.7, 3)
        radius = 1.0 - 0.2 * lump - 0.03 * dent
        vert.co = Vector((d.x * squash[0], d.y * squash[1], d.z * squash[2])) * radius
    # As large as its sphere allows: the farthest point on it.
    farthest = max(vert.co.length for vert in b.bm.verts)
    for vert in b.bm.verts:
        vert.co *= 0.4995 / farthest

    cavity = b.cavity()
    vein_normal = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.4, 0.4))).normalized()
    vein_offset = rng.uniform(-0.08, 0.08)
    light = art.scale_color(base, 2.1)
    dark = art.scale_color(base, 0.35)
    for vert in b.bm.verts:
        p = vert.co
        mottle = art.fbm(p * 2.6 + off, 3)
        color = art.scale_color(base, 1.0 + 0.16 * mottle)
        # Mineral grains: a few lighter and darker flecks.
        grain = art.fbm(p * 14.0 + off * 0.3, 2)
        if grain > 0.32:
            color = art.mix(color, light, art.smoothstep(0.32, 0.5, grain) * 0.6)
        elif grain < -0.34:
            color = art.mix(color, dark, art.smoothstep(-0.34, -0.52, grain) * 0.7)
        if vein:
            # A quartz vein: a wavy band where a plane cuts the stone.
            distance = abs(p.dot(vein_normal) - vein_offset + 0.03 * art.fbm(p * 5.0 + off, 2))
            color = art.mix(color, (0.52, 0.5, 0.46), art.smoothstep(0.035, 0.012, distance) * 0.85)
        c = cavity[vert]
        shade = 1.0 - 0.38 * max(c, 0.0) + 0.10 * max(-c, 0.0)
        # The lower part sits in the sand: slightly darker, as in the shade.
        shade *= 1.0 - 0.18 * art.smoothstep(-0.05, -0.45, p.z)
        roughness = 0.42 + 0.12 * art.fbm01(p * 4.0 + off, 2)
        b.set_color(vert, art.scale_color(color, shade), roughness)
    b.project_uvs("sphere")
    return b


# --- Lava rocks (scape.lava_rock: rounded, 12 x 13 x 9 cm) ------------------------------------

LAVA_ROCKS = [
    ("SM_Rock_Lava_01", 101, (1.00, 0.94, 0.90)),
    ("SM_Rock_Lava_02", 131, (0.90, 1.00, 0.84)),
    ("SM_Rock_Lava_03", 167, (1.00, 0.88, 1.00)),
]


def lava_rock(name, seed, squash):
    b = art.Builder("rounded")
    bmesh.ops.create_icosphere(b.bm, subdivisions=6, radius=0.5)
    off = art.seed_offset(seed)
    # The lump: a squashed, lumpy sphere, cut flat where a few planes break it (inward only, so it
    # stays inside its sphere), so it reads as a fractured rock rather than a ball.
    rng = random.Random(seed)
    planes = []
    for _ in range(5):
        normal = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.6, 1.0))).normalized()
        planes.append((normal, rng.uniform(0.27, 0.36)))
    for vert in b.bm.verts:
        d = vert.co.normalized()
        lump = art.fbm01(d * 1.3 + off, 3)
        point = Vector((d.x * squash[0], d.y * squash[1], d.z * squash[2])) * (0.5 * (1.0 - 0.26 * lump))
        for normal, cut in planes:
            over = point.dot(normal) - cut
            if over > 0.0:
                point -= normal * (over * 0.9)
        vert.co = point
    # Then its surface, pressed in towards the centre: crags, pits and pores everywhere, the cut
    # faces too.
    pits = {}
    for vert in b.bm.verts:
        d = vert.co.normalized()
        crag = 1.0 - art.ridged(d * 2.6 + off * 1.3, 3)
        f1, _f2 = art.cells(d * 7.0 + off)
        pit = art.smoothstep(0.42, 0.05, f1)
        g1, _g2 = art.cells(d * 15.0 + off * 0.7)
        pore = art.smoothstep(0.38, 0.05, g1)
        pits[vert] = max(pit, pore * 0.8)
        vert.co *= 1.0 - 0.10 * crag - 0.07 * pit - 0.03 * pore
    farthest = max(vert.co.length for vert in b.bm.verts)
    for vert in b.bm.verts:
        vert.co *= 0.4995 / farthest

    cavity = b.cavity()
    base = (0.05, 0.036, 0.031)
    rust = (0.15, 0.058, 0.032)
    ridge = (0.11, 0.092, 0.082)
    for vert in b.bm.verts:
        p = vert.co
        color = art.scale_color(base, 1.0 + 0.2 * art.fbm(p * 3.0 + off, 3))
        color = art.mix(color, rust, art.smoothstep(0.52, 0.75, art.fbm01(p * 2.2 + off * 0.5, 3)) * 0.8)
        c = cavity[vert]
        color = art.mix(color, ridge, art.clamp(-c, 0.0, 1.0) * 0.55)
        shade = (1.0 - 0.55 * pits[vert]) * (1.0 - 0.3 * max(c, 0.0))
        shade *= 1.0 - 0.15 * art.smoothstep(-0.05, -0.45, p.z)
        b.set_color(vert, art.scale_color(color, shade), 0.86 + 0.06 * pits[vert])
    b.project_uvs("sphere")
    return b


# --- Slate slabs (scape.slate_slab: block, 16 x 24 x 4 cm) ------------------------------------

SLATE_SLABS = [
    ("SM_Rock_Slate_01", 211, 6),
    ("SM_Rock_Slate_02", 239, 5),
]


def slate_slab(name, seed, layers):
    b = art.Builder("block")
    bmesh.ops.create_cube(b.bm, size=1.0)
    bmesh.ops.subdivide_edges(b.bm, edges=list(b.bm.edges), cuts=31, use_grid_fill=True)
    off = art.seed_offset(seed)
    layer_inset = [0.1 * art.hash01(seed, layer) for layer in range(layers)]
    layer_tone = [0.78 + 0.45 * art.hash01(seed, layer, 7) for layer in range(layers)]
    tone = {}
    for vert in b.bm.verts:
        x, y, z = vert.co
        # Round the outline's corners: squares of each size to rounded squares of the same size.
        square = max(abs(x), abs(y)) * 2.0
        rounded = ((abs(2.0 * x)) ** 10 + (abs(2.0 * y)) ** 10) ** (1.0 / 10.0)
        if rounded > 1e-9:
            x *= square / rounded
            y *= square / rounded
        # A ragged outline, and strata that stand in and out on the sides.
        angle = math.atan2(y, x)
        layer = min(layers - 1, max(0, int((z + 0.5) * layers)))
        # Each layer broke along its own ragged line, over the slab's common outline.
        ring = Vector((math.cos(angle) * 1.6, math.sin(angle) * 1.6, 0.0))
        layer_ring = Vector((math.cos(angle) * 3.0, math.sin(angle) * 3.0, layer * 2.7))
        inset = (0.08 * art.fbm01(ring + off, 3) + 0.06 * art.fbm01(layer_ring + off * 1.1, 3)
                 + 0.02 * art.fbm01(Vector((x, y, z)) * 7.0 + off, 2) + layer_inset[layer])
        x *= 1.0 - inset
        y *= 1.0 - inset
        # A terraced top: the upper layers flake off in steps.
        flake = art.fbm01(Vector((x * 2.2, y * 2.2, 0.0)) + off * 1.3, 3)
        steps = math.floor(flake * 3.0) / 3.0
        drop = 0.3 * (steps + 0.15 * (flake * 3.0 - math.floor(flake * 3.0)))
        z = -0.5 + (z + 0.5) * (1.0 - drop)
        vert.co = Vector((x, y, z))
        tone[vert] = layer_tone[layer]

    cavity = b.cavity()
    base = (0.045, 0.05, 0.06)
    edge = (0.10, 0.104, 0.11)
    rust = (0.085, 0.058, 0.038)
    for vert in b.bm.verts:
        p = vert.co
        color = art.scale_color(base, tone[vert] * (1.0 + 0.12 * art.fbm(p * 4.0 + off, 3)))
        color = art.mix(color, rust, art.smoothstep(0.58, 0.8, art.fbm01(p * 2.0 + off * 0.4, 3)) * 0.55)
        if vert.normal.z > 0.7:
            color = art.scale_color(color, 1.12)
        c = cavity[vert]
        color = art.mix(color, edge, art.clamp(-c, 0.0, 1.0) * 0.6)
        shade = 1.0 - 0.35 * max(c, 0.0)
        roughness = 0.48 if vert.normal.z > 0.7 else 0.6
        b.set_color(vert, art.scale_color(color, shade), roughness)
    b.project_uvs("top")
    return b


# --- Branch driftwood (scape.branch_driftwood: lying, 6 deep x 30 long x 6 high cm) -----------

DRIFTWOOD = [
    # name, seed, stubs: (position along, angle around from up in degrees, lean along)
    ("SM_Driftwood_Branch_01", 307, [(0.12, 35.0, 1.0), (-0.22, -60.0, -1.0), (0.3, -40.0, 1.0)]),
    ("SM_Driftwood_Branch_02", 331, [(0.02, -25.0, 1.0), (-0.3, 70.0, -1.0)]),
]

AROUND = 40      # vertices around the branch
ALONG = 96       # rings along it
LIMIT = 0.488    # how far from the axis any point may go (the cylinder's radius is 0.5)


def branch_center(t, off):
    """The branch's centre line at t (-0.5..0.5 along its length): it wanders a little."""
    cx = 0.12 * math.sin(2.2 * math.pi * t + off.x) + 0.04 * math.sin(5.1 * math.pi * t + off.y)
    cz = 0.09 * math.sin(1.6 * math.pi * t + off.z) + 0.03 * math.sin(4.3 * math.pi * t + off.x)
    return cx, cz


def branch_radius(t, off):
    # One end broken off, the other tapering to a weathered point; two knots between.
    radius = 0.29
    radius *= 1.0 - 0.62 * art.smoothstep(0.18, 0.5, t)
    radius *= 1.0 - 0.12 * art.smoothstep(-0.2, -0.5, t)
    for knot, size in ((-0.08 + 0.05 * math.sin(off.x), 0.22), (0.28 + 0.04 * math.sin(off.y), 0.16)):
        radius *= 1.0 + size * math.exp(-((t - knot) / 0.035) ** 2)
    return radius


def driftwood(name, seed, stubs):
    b = art.Builder("lying")
    off = art.seed_offset(seed)
    twist = 2.4 + 0.8 * math.sin(off.x)
    rings = []
    surface = {}
    for i in range(ALONG + 1):
        u = i / ALONG
        t = -0.5 + u
        cx, cz = branch_center(t, off)
        radius = branch_radius(t, off)
        ring = []
        for k in range(AROUND):
            theta = 2.0 * math.pi * k / AROUND
            grain_point = Vector((math.cos(theta + twist * t) * 2.2, math.sin(theta + twist * t) * 2.2, t * 2.8)) + off
            groove = 1.0 - art.ridged(grain_point, 3)
            bump = art.fbm(Vector((math.cos(theta) * 1.3, math.sin(theta) * 1.3, t * 4.0)) + off * 0.5, 2)
            r = radius * (1.0 - 0.13 * groove + 0.06 * bump)
            y = t
            if i == 0:
                # The broken end: a ragged break, never past the item's end.
                y = -0.5 + 0.05 * art.fbm01(Vector((math.cos(theta) * 2.0, math.sin(theta) * 2.0, 0.0)) + off, 2)
            reach = math.hypot(cx, cz) + r
            if reach > LIMIT:
                r -= reach - LIMIT
            point = Vector((cx + r * math.cos(theta), y, cz + r * math.sin(theta)))
            vert = b.bm.verts.new(point)
            surface[vert] = (groove, i == 0)
            ring.append(vert)
        rings.append(ring)
    art.fill_tube(b, rings)

    for position, angle, lean in stubs:
        stub_tube(b, surface, off, position, math.radians(angle), lean)

    b.bm.normal_update()
    cavity = b.cavity()
    base = (0.13, 0.074, 0.04)
    groove_color = (0.045, 0.027, 0.016)
    ridge_color = (0.25, 0.165, 0.095)
    heartwood = (0.32, 0.21, 0.12)
    for vert in b.bm.verts:
        groove, broken = surface.get(vert, (0.3, False))
        p = vert.co
        color = art.scale_color(base, 1.0 + 0.14 * art.fbm(Vector((p.x * 3.0, p.y * 9.0, p.z * 3.0)) + off, 3))
        color = art.mix(color, groove_color, art.smoothstep(0.5, 0.95, groove) * 0.4)
        color = art.mix(color, ridge_color, art.smoothstep(0.25, 0.02, groove) * 0.35)
        # Fine grain: thin darker lines along the length.
        angle = math.atan2(p.z, p.x)
        fine = art.ridged(Vector((math.cos(angle) * 7.0, math.sin(angle) * 7.0, p.y * 1.2)) + off * 0.3, 2)
        color = art.scale_color(color, 1.0 - 0.22 * art.smoothstep(0.82, 0.98, fine))
        if broken:
            color = heartwood
        # Upper faces were longest in the light and the water: a little paler.
        color = art.scale_color(color, 1.0 + 0.12 * max(vert.normal.z, 0.0))
        c = cavity[vert]
        shade = 1.0 - 0.3 * max(c, 0.0) + 0.08 * max(-c, 0.0)
        b.set_color(vert, art.scale_color(color, shade), 0.74 + 0.12 * groove)
    b.project_uvs("cylinder_y")
    return b


def stub_tube(b, surface, off, position, angle, lean):
    """A short side branch growing out of the trunk at 'position', leaning along it."""
    cx, cz = branch_center(position, off)
    base_radius = branch_radius(position, off) * 0.48
    outward = Vector((math.sin(angle), 0.0, math.cos(angle)))
    # The item is five times longer than it is thick: in the unit box a side branch must lean far
    # out to show an angle once the game stretches it along its length.
    direction = (outward * 0.8 + Vector((0.0, lean * 0.6, 0.0))).normalized()
    start = Vector((cx, position, cz))
    length = 0.0
    # As long as the cylinder allows, at most 0.3 along the branch.
    while length < 0.3:
        tip = start + direction * (length + 0.01)
        if math.hypot(tip.x, tip.z) + 0.06 > LIMIT or abs(tip.y) > 0.46:
            break
        length += 0.01
    if length < 0.06:
        return
    side = Vector((0.0, 1.0, 0.0)).cross(direction)
    if side.length < 1e-6:
        side = Vector((1.0, 0.0, 0.0))
    side.normalize()
    up = direction.cross(side).normalized()
    rings = []
    steps = 14
    for i in range(steps + 1):
        u = i / steps
        center = start + direction * (length * u)
        radius = base_radius * (1.0 - 0.7 * u)
        ring = []
        for k in range(16):
            theta = 2.0 * math.pi * k / 16
            groove = 1.0 - art.ridged(Vector((math.cos(theta) * 2.0, math.sin(theta) * 2.0, u * 2.0)) + off * 1.9, 2)
            r = radius * (1.0 - 0.12 * groove)
            point = center + (side * math.cos(theta) + up * math.sin(theta)) * r
            reach = math.hypot(point.x, point.z)
            if reach > LIMIT:
                point.x *= LIMIT / reach
                point.z *= LIMIT / reach
            vert = b.bm.verts.new(point)
            surface[vert] = (groove, False)
            ring.append(vert)
        rings.append(ring)
    art.fill_tube(b, rings, closed_start=False, closed_end=True)


# --- Main ----------------------------------------------------------------------------------

# Hard edges: a slab's rims. Stones and wood stay smooth: a branch's grain grooves turn more than any
# angle that would harden only its broken end, and hard grooves shade in flat bands.
SHARP_ANGLE = {"block": 50.0}

def jobs():
    for name, seed, squash, base, vein in RIVER_STONES:
        yield name, "scape.river_stone", (lambda n=name, s=seed, q=squash, c=base, v=vein: river_stone(n, s, q, c, v))
    for name, seed, squash in LAVA_ROCKS:
        yield name, "scape.lava_rock", (lambda n=name, s=seed, q=squash: lava_rock(n, s, q))
    for name, seed, layers in SLATE_SLABS:
        yield name, "scape.slate_slab", (lambda n=name, s=seed, l=layers: slate_slab(n, s, l))
    for name, seed, stubs in DRIFTWOOD:
        yield name, "scape.branch_driftwood", (lambda n=name, s=seed, st=stubs: driftwood(n, s, st))


def main():
    options = art.arguments(os.path.join("Art", "Export", "Scape"), "MakeScape")
    art.reset_scene()
    made = []
    for name, item, build in jobs():
        if options["only"] and name not in options["only"]:
            continue
        builder = build()
        worst = builder.check_envelope(name)
        builder.check_outward(name)
        shape = builder.shape
        obj = builder.to_object(name, sharp_angle=SHARP_ANGLE.get(shape))
        result = art.export(obj, options["out"], shape, {"item": item})
        triangles = sum(len(p.vertices) - 2 for p in obj.data.polygons)
        print(f"[AQUARIA] {name}: {result}; {len(obj.data.vertices)} vertices, {triangles} triangles; "
              f"inside its '{shape}' envelope" + (f" (to {worst:.4f})" if worst > 0.0 else ""))
        made.append(name)
    if options["only"]:
        missing = options["only"] - set(made)
        if missing:
            raise art.ArtError(f"no such mesh: {', '.join(sorted(missing))}")
    # Laid out in a row, for looking at in Blender.
    for index, name in enumerate(made):
        bpy.data.objects[name].location.x = index * 1.3
    art.save_blend(options["blend"])
    print(f"[AQUARIA] MakeScape OK: {len(made)} meshes")


try:
    main()
except Exception as error:  # pylint: disable=broad-except
    print(f"[AQUARIA] MakeScape FAILED: {error}")
    import traceback
    traceback.print_exc()
    sys.exit(1)
