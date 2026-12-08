"""Make AQUARIA's fish meshes (M39): one for each species in Data/species.json.

Run headless through Scripts/RunBlender.ps1:
    powershell -ExecutionPolicy Bypass -File Scripts/RunBlender.ps1 -Script Scripts/Art/Blender/MakeFish.py
It writes Art/Export/Fish/<name>.fbx and .json and Saved/Art/MakeFish.blend to look at (-Out, -Blend
and -Only change them).

A fish is authored in the fish-local frame (aquaria_art's shape "fish": X forward, Y right, Z up,
origin at the fish's centre), 1 unit (100 cm) long, its snout toward x +0.5. The game scales it
uniformly to the fish's length (AquariaFishBodyPlan::ComputeArtTransform), and the fish material
bends it sideways in a wave from the snout to the tail (AquariaFishBodyPlan::GetArtBendFraction):
every vertex carries u along the fish, 0.5 - x, in the "Bend" UV channel.

The swim keeps a fish clear of the glass, the sand, the surface and the aquascape by bounds worked
out for the placeholder it replaces (a sphere body and a cone tail): how far any point of it reaches
from the centre, along the fish, up or down when it swims level and banks, and when it lies dead,
rolled onto its side (AquariaFishBodyPlan's GetMaxExtentFraction, GetMaxAxialExtentFraction,
GetLevelHalfHeightCm, GetRestingHalfHeightCm). Every vertex is checked against them here at the
species' proportions (Bounds), bent as far as the material can bend it, so the art changes nothing
the swim keeps clear; Aquaria.Art.FishMeshes checks the same in the game. In effect a fish, its fins
included, keeps within its placeholder's height and width: its fins are a little smaller than a
real fish's.

Each species' look is a few curves (the body's height above and below its axis and its width, along
the fish, as shares of the placeholder's), its fins (single sheets: the material draws both sides),
its eyes and its colours (vertex colours, painted from where a vertex is along and around the fish).
Logs "[AQUARIA] MakeFish OK" when every mesh was made and checked.
"""

import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aquaria_art as art  # noqa: E402  (after the path is set)

MATERIAL = "fish"
SHAPE = "fish"
SECOND_UV = "Bend"

# AquariaFishBodyPlan (Source/Aquaria/Public/Fish/AquariaFishBodyPlan.h): the placeholder's plan,
# which the swim's bounds are worked out from, and the art's bend. The record keeps the bend it was
# checked with; ImportArt.py refuses a fish material that bends further, and Aquaria.Art.FishMeshes
# checks the record's and the material's bend against the code's.
BODY_LENGTH = 0.72
BODY_CENTER = 0.14
TAIL_LENGTH = 0.32
TAIL_OVERLAP = 0.05
TAIL_HEIGHT_SHARE = 0.9
TAIL_THICKNESS_SHARE = 0.08
MIN_TAIL_THICKNESS_CM = 0.05
BODY_SWAY_SHARE = 0.15
TAIL_PHASE_LAG = 0.6
MAX_BANK_DEG = 20.0
BEND_HEAD = 0.04
BEND_TAIL = 0.26
BEND_WAVE = 2.4
# Kept this far inside the bounds, as a share of the fish's length (the export's rounding).
BOUNDS_MARGIN = 0.002
RESTING_ROLLS_DEG = range(0, 91, 5)
# The fins' and eyes' roots sink this far into the body, as a share of length, so no seam shows.
SINK = 0.004
# How far out a pair of fins may reach, as a share of the placeholder's half-width, and how high a
# fin on the back or the belly may reach, of its half-height.
PAIRED_FIN_WIDTH_SHARE = 0.95
MEDIAN_FIN_HEIGHT_SHARE = 0.96


# --- The swim's bounds ------------------------------------------------------------------------

class Bounds:
    """The swim's bounds for a species, as shares of its length (see the docstring)."""

    def __init__(self, height, width, swing_deg, length_cm):
        self.height = height
        self.width = width
        swing = math.radians(art.clamp(swing_deg, 0.0, 90.0))
        self.swing_sine = math.sin(swing)
        hinge = abs(BODY_CENTER - 0.5 * BODY_LENGTH + TAIL_OVERLAP)
        half_thickness = 0.5 * max(TAIL_THICKNESS_SHARE * width * length_cm, MIN_TAIL_THICKNESS_CM) / length_cm
        fin_half = 0.5 * TAIL_HEIGHT_SHARE * height
        body_reach = BODY_CENTER + max(0.5 * BODY_LENGTH, 0.5 * height, 0.5 * width)
        tail_reach = math.sqrt((hinge + TAIL_LENGTH) ** 2 + fin_half ** 2 + half_thickness * (half_thickness + 2.0 * hinge))
        self.extent = max(body_reach, tail_reach)
        self.axial = max(body_reach, hinge + math.sqrt(TAIL_LENGTH ** 2 + half_thickness ** 2))
        self.sin_bank = math.sin(math.radians(MAX_BANK_DEG))
        semi = 0.5 * BODY_LENGTH
        body_y = math.sqrt((semi * math.sin(BODY_SWAY_SHARE * swing)) ** 2 + (0.5 * width) ** 2)
        tail_y = TAIL_LENGTH * math.sin(swing) + half_thickness
        self.level = max(body_y * self.sin_bank + 0.5 * height, tail_y * self.sin_bank + fin_half)
        rest_sway = abs(math.sin(TAIL_PHASE_LAG)) * BODY_SWAY_SHARE * swing
        self.rest = ((math.sqrt((semi * math.sin(rest_sway)) ** 2 + (0.5 * width) ** 2), 0.5 * height), (half_thickness, fin_half))
        self.rolls = [(roll, math.sin(math.radians(roll)), math.cos(math.radians(roll))) for roll in RESTING_ROLLS_DEG]

    def bend_reach(self, u):
        """How far the material moves a vertex at u sideways at most (at some phase), share of length."""
        return self.swing_sine * (BEND_HEAD + BEND_TAIL * u * u)

    def excess(self, point):
        """How far the point goes beyond the bounds at worst (bent as far as it can be), and which."""
        x, y, z = point
        reach_y = abs(y) + self.bend_reach(art.clamp(0.5 - x, 0.0, 1.0))
        worst = (math.sqrt(x * x + reach_y * reach_y + z * z) - self.extent, "reach from the centre")
        worst = max(worst, (abs(x) - self.axial, "length"))
        worst = max(worst, (reach_y * self.sin_bank + abs(z) - self.level, "height swimming level"))
        for roll, sine, cosine in self.rolls:
            limit = max(self.rest[0][0] * sine + self.rest[0][1] * cosine, self.rest[1][0] * sine + self.rest[1][1] * cosine)
            worst = max(worst, (abs(y) * sine + abs(z) * cosine - limit, f"height lying dead at {roll} deg"))
        return worst


# --- Curves ------------------------------------------------------------------------------------

class Curve:
    """A smooth curve through (t, value) points that never overshoots them (monotone cubic)."""

    def __init__(self, points):
        self.t = [p[0] for p in points]
        self.v = [p[1] for p in points]
        count = len(points)
        slopes = [(self.v[i + 1] - self.v[i]) / (self.t[i + 1] - self.t[i]) for i in range(count - 1)]
        tangents = [slopes[0]] + [0.0] * (count - 2) + [slopes[-1]]
        for i in range(1, count - 1):
            if slopes[i - 1] * slopes[i] > 0.0:
                tangents[i] = 2.0 / (1.0 / slopes[i - 1] + 1.0 / slopes[i])
        self.m = tangents

    def __call__(self, t):
        t = art.clamp(t, self.t[0], self.t[-1])
        i = 0
        while i < len(self.t) - 2 and t > self.t[i + 1]:
            i += 1
        h = self.t[i + 1] - self.t[i]
        s = (t - self.t[i]) / h
        h00 = 2 * s ** 3 - 3 * s ** 2 + 1
        h10 = s ** 3 - 2 * s ** 2 + s
        h01 = -2 * s ** 3 + 3 * s ** 2
        h11 = s ** 3 - s ** 2
        return h00 * self.v[i] + h10 * h * self.m[i] + h01 * self.v[i + 1] + h11 * h * self.m[i + 1]


def scaled(points, factor):
    return Curve([(t, v * factor) for t, v in points])


def band(value, low, high, soft):
    """1 within low..high, 0 outside, with soft edges."""
    return art.smoothstep(low - soft, low + soft, value) * (1.0 - art.smoothstep(high - soft, high + soft, value))


def signed_power(value, power):
    return math.copysign(abs(value) ** power, value)


# --- The body -----------------------------------------------------------------------------------

class Body:
    """A fish's body along t (0 at the snout, at x front; 1 at the end of the tail's stalk, at x
    back): its height above and below the axis and its half-width, each section a superellipse
    (power 2 an ellipse; more, squarer: a flat belly)."""

    def __init__(self, spec, front, back, top, bottom, width, top_power=2.2, bottom_power=2.2):
        self.front = front
        self.back = back
        self.top = scaled(top, spec.half_height)
        self.bottom = scaled(bottom, spec.half_height)
        self.width = scaled(width, spec.half_width)
        self.top_power = top_power
        self.bottom_power = bottom_power

    def x(self, t):
        return art.lerp(self.front, self.back, t)

    def t_at(self, x):
        return art.clamp((self.front - x) / (self.front - self.back), 0.0, 1.0)

    def section(self, t, angle):
        """(y, z) on the section at t, angle 0 at the top, pi/2 on the right (+Y)."""
        s = math.sin(angle)
        c = math.cos(angle)
        power = self.top_power if c >= 0.0 else self.bottom_power
        half = self.top(t) if c >= 0.0 else self.bottom(t)
        return self.width(t) * signed_power(s, 2.0 / power), half * signed_power(c, 2.0 / power)

    def outline(self, t, count, samples=512):
        """count points around the section at t, evenly spaced along its outline (not by angle, which
        leaves a squarish section's flanks, where stripes run, with few points), from the top toward
        the right (+Y)."""
        dense = [self.section(t, 2.0 * math.pi * k / samples) for k in range(samples + 1)]
        lengths = [0.0]
        for (y0, z0), (y1, z1) in zip(dense, dense[1:]):
            lengths.append(lengths[-1] + math.hypot(y1 - y0, z1 - z0))
        total = lengths[-1]
        points = []
        k = 0
        for j in range(count):
            target = total * j / count
            while k < samples - 1 and lengths[k + 1] < target:
                k += 1
            span = max(lengths[k + 1] - lengths[k], 1e-12)
            share = (target - lengths[k]) / span
            points.append((art.lerp(dense[k][0], dense[k + 1][0], share), art.lerp(dense[k][1], dense[k + 1][1], share)))
        return points

    def surface_y(self, x, z):
        """The body's half-width at x, at height z (0 above or below the body)."""
        t = self.t_at(x)
        half = self.top(t) if z >= 0.0 else self.bottom(t)
        power = self.top_power if z >= 0.0 else self.bottom_power
        share = min(abs(z) / max(half, 1e-6), 1.0)
        return self.width(t) * (1.0 - share ** power) ** (1.0 / power)

    def height_share(self, t, z):
        """z as a share of the body's height there: 1 at the top, -1 at the bottom."""
        half = self.top(t) if z >= 0.0 else self.bottom(t)
        return art.clamp(z / max(half, 1e-6), -1.0, 1.0)


class Fish:
    """A fish being built: its builder, body and bounds."""

    def __init__(self, spec):
        self.spec = spec
        self.builder = art.Builder(SHAPE, second_uv=SECOND_UV)
        self.body = None

    @property
    def bm(self):
        return self.builder.bm

    def vertex(self, point, color):
        vert = self.bm.verts.new(point)
        rgb, roughness = color
        self.builder.set_color(vert, rgb, roughness)
        return vert

    def add_body(self, body, rings, around, paint):
        """The body's surface: rings closer together at the snout, closed at both ends."""
        self.body = body
        loops = []
        for i in range(rings):
            t = (i / (rings - 1)) ** 1.3
            ring = []
            for y, z in body.outline(t, around):
                point = Vector((body.x(t), y, z))
                ring.append(self.vertex(point, paint(t, body.height_share(t, z), point)))
            loops.append(ring)
        before = set(self.bm.verts)
        art.fill_tube(self.builder, loops)
        for vert in set(self.bm.verts) - before:  # the caps' hubs
            t = body.t_at(vert.co.x)
            rgb, roughness = paint(t, 0.0, vert.co)
            self.builder.set_color(vert, rgb, roughness)

    def add_sheet(self, base, tips, rows, paint, curve=0.0):
        """A fin: a sheet from a line of base points to as many tip points. paint(a, b, point): a
        0..1 along the base, b 0..1 from the base to the tips. curve bows the rows sideways (Y)."""
        cols = len(base)
        grid = []
        for k in range(rows + 1):
            b = k / rows
            row = []
            for j in range(cols):
                a = j / (cols - 1)
                point = base[j].lerp(tips[j], b)
                point.y += curve * math.sin(math.pi * b) * (1.0 - abs(2.0 * a - 1.0))
                row.append(self.vertex(point, paint(a, b, point)))
            grid.append(row)
        for k in range(rows):
            for j in range(cols - 1):
                self.bm.faces.new((grid[k][j], grid[k][j + 1], grid[k + 1][j + 1], grid[k + 1][j]))

    def median_fin(self, t0, t1, heights, rake, paint, top=True, cols=8, rows=5):
        """A fin on the back (top) or the belly along t0..t1: heights(a) and rake(a) (how far its
        tip lies behind its base) as shares of the half-height, a 0..1 along its base."""
        body = self.body
        sign = 1.0 if top else -1.0
        limit = MEDIAN_FIN_HEIGHT_SHARE * self.spec.half_height
        columns = []
        for j in range(cols):
            a = j / (cols - 1)
            t = art.lerp(t0, t1, a)
            edge = body.top(t) if top else body.bottom(t)
            columns.append((a, body.x(t), edge, heights(a) * self.spec.half_height))
        # Within the placeholder's height: the whole fin is made lower if any of it would reach past.
        fit = min([1.0] + [(limit - edge) / height for _a, _x, edge, height in columns if height > 0.0 and edge + height > limit])
        base = []
        tips = []
        for a, x, edge, height in columns:
            base.append(Vector((x, 0.0, sign * (edge - SINK))))
            tips.append(Vector((x - rake(a) * self.spec.half_height * fit, 0.0, sign * (edge + max(height * fit, 0.0)))))
        self.add_sheet(base, tips, rows, paint)

    def caudal_fin(self, tip_x, notch_x, spread, paint, rounded=False, cols=11, rows=6):
        """The tail fin, from the end of the tail's stalk: its lobes reach tip_x at spread (a share
        of the placeholder tail fin's half-height), its middle notch_x (rounded: its middle reaches
        furthest, to notch_x)."""
        body = self.body
        spec = self.spec
        base_x = body.x(1.0) + 0.012
        reach = spread * 0.5 * TAIL_HEIGHT_SHARE * spec.height
        base = []
        tips = []
        for j in range(cols):
            s = -1.0 + 2.0 * j / (cols - 1)
            base_z = s * (body.top(1.0) if s >= 0.0 else body.bottom(1.0)) * 0.8
            if rounded:
                x = art.lerp(notch_x, tip_x, s * s)
            else:
                x = art.lerp(notch_x, tip_x, abs(s) ** 1.2)
            base.append(Vector((base_x, 0.0, base_z)))
            tips.append(Vector((x, 0.0, s * reach)))
        self.add_sheet(base, tips, rows, paint)

    def paired_fins(self, t, height_share, length, width, back_deg, out_deg, down_deg, paint, cols=4, rows=4, shape=None):
        """A fin on each side, rooted at t at height_share of the body's height there, its base
        width long (up the body), swept back, out and down by those angles, length long (shares
        of length); shape(a) its rays' lengths along the base (rounded by default)."""
        body = self.body
        x0 = body.x(t)
        z0 = height_share * (body.top(t) if height_share >= 0.0 else body.bottom(t))
        back = math.radians(back_deg)
        out = math.radians(out_deg)
        down = math.radians(down_deg)
        for side in (1.0, -1.0):
            direction = Vector((-math.cos(out) * math.cos(down), side * math.sin(out) * math.cos(down), -math.sin(down)))
            base = []
            reaches = []
            for j in range(cols):
                a = j / (cols - 1)
                z = z0 + (a - 0.5) * width
                y = side * (body.surface_y(x0, z) - SINK)
                base.append(Vector((x0 + (a - 0.5) * width * math.tan(back), y, z)))
                reaches.append(direction * (length * (shape(a) if shape else 0.7 + 0.3 * math.sin(math.pi * a))))
            # Within the placeholder's height (the whole fin shorter if any of it would reach past)
            # and width (a dead fish lying on its side may be no wider).
            limit = MEDIAN_FIN_HEIGHT_SHARE * self.spec.half_height
            fit = min([1.0] + [(limit - abs(root.z)) / abs(reach.z) for root, reach in zip(base, reaches) if abs(root.z + reach.z) > limit])
            tips = []
            for root, reach in zip(base, reaches):
                tip = root + reach * max(fit, 0.0)
                tip.y = side * min(abs(tip.y), PAIRED_FIN_WIDTH_SHARE * self.spec.half_width)
                tips.append(tip)
            self.add_sheet(base, tips, rows, paint)

    def eyes(self, x, height_share, radius, iris):
        """An eye on each side: a low dome on the body, a black pupil in a ring of iris."""
        body = self.body
        t = body.t_at(x)
        z0 = height_share * (body.top(t) if height_share >= 0.0 else body.bottom(t))
        radii = (0.0, 0.42, 0.62, 1.0)
        segments = 14
        pupil = ((0.012, 0.012, 0.016), 0.25)
        rim = (art.scale_color(iris, 0.55), 0.35)
        colors = (pupil, pupil, (iris, 0.3), rim)
        for side in (1.0, -1.0):
            rings = []
            for ring_index, share in enumerate(radii):
                count = 1 if share == 0.0 else segments
                ring = []
                for k in range(count):
                    angle = 2.0 * math.pi * k / segments
                    px = x + radius * share * math.cos(angle)
                    pz = z0 + radius * share * math.sin(angle)
                    dome = 0.22 * radius * (1.0 - share * share)
                    y = side * (body.surface_y(px, pz) + 0.0015 + dome)
                    ring.append(self.vertex(Vector((px, y, pz)), colors[ring_index]))
                rings.append(ring)
            faces = []
            centre = rings[0][0]
            for k in range(segments):
                faces.append(self.bm.faces.new((centre, rings[1][k], rings[1][(k + 1) % segments])))
            for inner, outer in zip(rings[1:], rings[2:]):
                for k in range(segments):
                    n = (k + 1) % segments
                    faces.append(self.bm.faces.new((inner[k], outer[k], outer[n], inner[n])))
            # Facing out of the body (the material draws both sides; the normals light it).
            facing = 0.0
            for face in faces:
                face.normal_update()
                facing += face.normal.y * side
            if facing < 0.0:
                bmesh.ops.reverse_faces(self.bm, faces=faces)

    def finish(self):
        """u along the fish for every vertex (the bend), side UVs, and the bounds checked."""
        for vert in self.bm.verts:
            self.builder.set_bend(vert, 0.5 - vert.co.x)
        self.builder.project_uvs("side")
        worst = (-1.0, "")
        where = None
        for vert in self.bm.verts:
            excess = self.spec.bounds.excess(vert.co)
            if excess > worst:
                worst = excess
                where = vert.co.copy()
        if worst[0] > -BOUNDS_MARGIN:
            raise art.ArtError(f"{self.spec.name}: a vertex at ({where.x:.4f}, {where.y:.4f}, {where.z:.4f}) goes "
                               f"{worst[0] + BOUNDS_MARGIN:.4f} beyond the swim's bound ({worst[1]}), margin included")
        self.builder.worst_bound = worst
        return self.builder


# --- Painting -----------------------------------------------------------------------------------

def gill(t, h, t_gill):
    """1 on the gill cover's rim: an arc behind the eye."""
    return band(t - 0.012 * h * h, t_gill - 0.006, t_gill + 0.006, 0.006) * (1.0 - art.smoothstep(0.75, 0.95, abs(h)))


def rays(a, count, strength):
    """Darker fin rays across a fin's base (a 0..1), count of them."""
    wave = 0.5 + 0.5 * math.cos(2.0 * math.pi * a * count)
    return 1.0 - strength * wave ** 4


def mottle(point, seed, scale, amount):
    """A gentle variation, 1 - amount .. 1 + amount, so no colour lies flat."""
    return 1.0 + amount * art.fbm(Vector(point) * scale + art.seed_offset(seed), 3)


def tint(color, factor):
    rgb, roughness = color
    return art.scale_color(rgb, factor), roughness


def blend(base, top, share):
    return art.mix(base[0], top[0], share), art.lerp(base[1], top[1], share)


# --- The species ---------------------------------------------------------------------------------

class Spec:
    """A species' data from Data/species.json."""

    def __init__(self, entry, name):
        self.id = entry["id"]
        self.name = name
        self.height = float(entry["visual"]["body_height_ratio"])
        self.width = float(entry["visual"]["body_width_ratio"])
        self.half_height = 0.5 * self.height
        self.half_width = 0.5 * self.width
        self.swing_deg = float(entry["animation"]["tail_swing_deg"])
        self.length_cm = float(entry["adult_length_cm"])
        self.bounds = Bounds(self.height, self.width, self.swing_deg, self.length_cm)


def neon_tetra(spec):
    fish = Fish(spec)
    back = ((0.30, 0.28, 0.16), 0.55)
    silver = ((0.80, 0.82, 0.85), 0.3)
    blue = ((0.03, 0.50, 0.95), 0.18)
    red = ((0.82, 0.05, 0.035), 0.38)

    def paint(t, h, point):
        color = blend(silver, back, art.smoothstep(-0.05, 0.35, h))
        color = blend(color, red, art.smoothstep(0.42, 0.52, t) * (1.0 - art.smoothstep(-0.05, 0.08, h)) * (1.0 - art.smoothstep(0.96, 1.0, t)))
        color = blend(color, blue, band(h, 0.1, 0.5, 0.07) * band(t, 0.13, 0.86, 0.035))
        color = tint(color, 1.0 - 0.3 * gill(t, h, 0.2))
        return tint(color, mottle(point, 11, 40.0, 0.06))

    fish.add_body(Body(spec, 0.47, -0.2,
                       [(0, 0.05), (0.03, 0.3), (0.12, 0.55), (0.3, 0.72), (0.5, 0.68), (0.75, 0.42), (1, 0.21)],
                       [(0, 0.05), (0.03, 0.28), (0.12, 0.52), (0.3, 0.66), (0.5, 0.64), (0.72, 0.42), (1, 0.19)],
                       [(0, 0.08), (0.04, 0.45), (0.18, 0.75), (0.38, 0.82), (0.6, 0.65), (0.85, 0.38), (1, 0.2)]),
                  40, 32, paint)
    clear = ((0.58, 0.62, 0.65), 0.35)

    def fin(a, b, point):
        return tint(clear, rays(a, 4, 0.15))

    def anal(a, b, point):
        return blend(tint(clear, rays(a, 5, 0.15)), ((0.95, 0.95, 0.95), 0.3), art.smoothstep(0.6, 0.95, b) * (1.0 - a))

    fish.median_fin(0.44, 0.56, lambda a: art.lerp(0.32, 0.05, a), lambda a: 0.35, fin)
    fish.median_fin(0.8, 0.86, lambda a: 0.12 * math.sin(math.pi * a) + 0.02, lambda a: 0.05, fin, cols=4, rows=2)
    fish.median_fin(0.58, 0.84, lambda a: art.lerp(0.34, 0.1, a), lambda a: 0.3, anal, top=False)
    fish.paired_fins(0.17, -0.35, 0.07, 0.02, 0.0, 28.0, 10.0, fin)
    fish.paired_fins(0.4, -0.85, 0.05, 0.012, 0.0, 12.0, 30.0, fin, cols=3, rows=3)

    def caudal(a, b, point):
        return tint(clear, rays(a, 5, 0.12))

    fish.caudal_fin(-0.475, -0.40, 0.95, caudal)
    fish.eyes(0.36, 0.15, 0.042, (0.55, 0.62, 0.72))
    return fish.finish()


def bronze_corydoras(spec):
    fish = Fish(spec)
    bronze = ((0.46, 0.34, 0.14), 0.42)
    sheen = ((0.20, 0.34, 0.16), 0.28)
    belly = ((0.82, 0.72, 0.58), 0.55)
    head = ((0.55, 0.42, 0.30), 0.45)

    def paint(t, h, point):
        color = blend(bronze, sheen, 0.75 * band(h, -0.35, 0.55, 0.15) * band(t, 0.18, 0.92, 0.05))
        color = tint(color, 1.0 - 0.25 * art.smoothstep(0.55, 0.9, h))
        color = blend(color, belly, art.smoothstep(-0.3, -0.6, h))
        color = blend(color, head, 1.0 - art.smoothstep(0.1, 0.2, t))
        plates = band(math.fmod(t * 10.0, 1.0), 0.0, 0.22, 0.04) * band(t, 0.2, 0.95, 0.02)
        seam = band(h, 0.05, 0.13, 0.03) * band(t, 0.2, 0.97, 0.02)
        color = tint(color, 1.0 - 0.18 * max(plates * (1.0 - art.smoothstep(-0.3, -0.5, h)), seam))
        color = tint(color, 1.0 - 0.3 * gill(t, h, 0.19))
        return tint(color, mottle(point, 23, 30.0, 0.08))

    fish.add_body(Body(spec, 0.47, -0.2,
                       [(0, 0.08), (0.04, 0.36), (0.15, 0.62), (0.32, 0.72), (0.5, 0.64), (0.75, 0.42), (1, 0.22)],
                       [(0, 0.12), (0.04, 0.26), (0.15, 0.46), (0.35, 0.54), (0.6, 0.46), (0.85, 0.28), (1, 0.2)],
                       [(0, 0.1), (0.05, 0.45), (0.2, 0.74), (0.42, 0.76), (0.7, 0.52), (1, 0.18)],
                       bottom_power=3.5),
                  40, 32, paint)
    tan = ((0.58, 0.50, 0.36), 0.4)

    def spotted(a, b, point):
        spots = band(math.fmod(b * 3.0 + a * 0.5, 1.0), 0.35, 0.6, 0.08) * band(math.fmod(a * 4.0, 1.0), 0.3, 0.7, 0.1)
        return tint(tan, rays(a, 4, 0.12) * (1.0 - 0.35 * spots))

    def plain(a, b, point):
        return tint(tan, rays(a, 3, 0.1))

    fish.median_fin(0.2, 0.34, lambda a: art.lerp(0.36, 0.08, a), lambda a: 0.3, spotted)
    fish.median_fin(0.8, 0.88, lambda a: 0.14 * math.sin(math.pi * a) + 0.03, lambda a: 0.05, plain, cols=4, rows=2)
    fish.median_fin(0.7, 0.8, lambda a: art.lerp(0.22, 0.06, a), lambda a: 0.15, plain, top=False, cols=5, rows=3)
    fish.paired_fins(0.18, -0.6, 0.11, 0.03, 0.0, 34.0, 18.0, spotted)
    fish.paired_fins(0.44, -0.8, 0.06, 0.02, 0.0, 22.0, 24.0, plain, cols=3, rows=3)
    barbel = ((0.62, 0.52, 0.40), 0.5)
    fish.paired_fins(0.02, -0.5, 0.035, 0.004, 0.0, 30.0, 28.0, lambda a, b, p: barbel, cols=2, rows=3, shape=lambda a: 1.0)
    fish.caudal_fin(-0.475, -0.41, 0.93, spotted)
    fish.eyes(0.34, 0.3, 0.032, (0.55, 0.45, 0.20))
    return fish.finish()


def pearl_gourami(spec):
    fish = Fish(spec)
    base = ((0.50, 0.44, 0.45), 0.4)
    back = ((0.36, 0.31, 0.29), 0.5)
    pearl = ((0.93, 0.91, 0.87), 0.25)
    line = ((0.14, 0.11, 0.11), 0.45)
    throat = ((0.85, 0.36, 0.12), 0.35)

    def pearls(point, spacing=0.042, size=0.013):
        """Dots on a staggered grid in the fish's side view."""
        row = math.floor(point.z / spacing + 0.5)
        offset = 0.5 * spacing if row % 2 else 0.0
        cx = math.floor((point.x - offset) / spacing + 0.5) * spacing + offset
        cz = row * spacing
        distance = math.hypot(point.x - cx, point.z - cz)
        return 1.0 - art.smoothstep(size * 0.5, size, distance)

    def paint(t, h, point):
        color = blend(base, back, art.smoothstep(0.55, 0.9, h))
        color = blend(color, pearl, 0.85 * pearls(point) * band(t, 0.12, 1.0, 0.03))
        wobble = 0.08 * math.sin(t * 38.0)
        color = blend(color, line, band(h, -0.1 + wobble, 0.1 + wobble, 0.06) * band(t, 0.02, 0.98, 0.02))
        color = blend(color, line, 1.0 - art.smoothstep(0.03, 0.06, math.hypot((t - 0.93) * 1.2, h * 0.25)))
        color = blend(color, throat, art.smoothstep(-0.2, -0.5, h) * (1.0 - art.smoothstep(0.3, 0.5, t)))
        color = tint(color, 1.0 - 0.3 * gill(t, h, 0.2))
        return tint(color, mottle(point, 31, 30.0, 0.05))

    fish.add_body(Body(spec, 0.475, -0.18,
                       [(0, 0.03), (0.04, 0.2), (0.15, 0.48), (0.35, 0.72), (0.55, 0.7), (0.8, 0.45), (1, 0.25)],
                       [(0, 0.04), (0.04, 0.2), (0.15, 0.46), (0.35, 0.7), (0.55, 0.68), (0.8, 0.42), (1, 0.24)],
                       [(0, 0.08), (0.05, 0.45), (0.2, 0.72), (0.4, 0.8), (0.65, 0.62), (1, 0.25)]),
                  48, 34, paint)
    tan = ((0.52, 0.46, 0.42), 0.4)

    def fin(a, b, point):
        color = tint(tan, rays(a, 5, 0.12))
        return blend(color, pearl, 0.8 * pearls(point, 0.036, 0.011))

    def anal(a, b, point):
        return blend(fin(a, b, point), throat, (1.0 - art.smoothstep(0.0, 0.2, a)) * 0.8 + 0.4 * art.smoothstep(0.8, 1.0, b))

    fish.median_fin(0.58, 0.8, lambda a: art.lerp(0.18, 0.22, a), lambda a: 0.35 + 0.2 * a, fin, cols=6)
    fish.median_fin(0.3, 1.0, lambda a: art.lerp(0.2, 0.26, a), lambda a: 0.15 + 0.5 * a * a, anal, top=False, cols=12)
    thread = ((0.86, 0.56, 0.22), 0.4)
    fish.paired_fins(0.24, -0.62, 0.3, 0.008, 0.0, 4.0, 22.0, lambda a, b, p: thread, cols=2, rows=8, shape=lambda a: 1.0)
    fish.paired_fins(0.2, -0.2, 0.06, 0.03, 0.0, 26.0, 8.0, fin)
    fish.caudal_fin(-0.465, -0.475, 0.9, fin, rounded=True)
    fish.eyes(0.37, 0.1, 0.034, (0.60, 0.22, 0.10))
    return fish.finish()


def harlequin_rasbora(spec):
    fish = Fish(spec)
    copper = ((0.90, 0.42, 0.25), 0.35)
    back = ((0.55, 0.40, 0.28), 0.45)
    silver = ((0.85, 0.80, 0.76), 0.3)
    black = ((0.035, 0.03, 0.045), 0.4)

    def wedge(t, h):
        """The black wedge: tall below the back fin, narrowing to a point at the tail's stalk."""
        edges = ((0.47, 0.78), (0.5, -0.55), (0.98, 0.08))
        share = 1.0
        for (t0, h0), (t1, h1) in zip(edges, edges[1:] + edges[:1]):
            # Distance to each edge, positive inside (the triangle is counter-clockwise in (2t, h)).
            ex, ey = 2.0 * (t1 - t0), h1 - h0
            length = math.hypot(ex, ey)
            inside = (ex * (h - h0) - ey * 2.0 * (t - t0)) / length
            share = min(share, art.smoothstep(-0.06, 0.06, inside))
        return share

    def paint(t, h, point):
        color = blend(copper, back, art.smoothstep(0.55, 0.9, h))
        color = blend(color, silver, art.smoothstep(-0.2, -0.55, h) * (1.0 - art.smoothstep(0.35, 0.55, t)))
        color = blend(color, black, wedge(t, h))
        color = tint(color, 1.0 - 0.3 * gill(t, h, 0.2))
        return tint(color, mottle(point, 41, 40.0, 0.06))

    fish.add_body(Body(spec, 0.47, -0.2,
                       [(0, 0.04), (0.04, 0.25), (0.15, 0.55), (0.35, 0.74), (0.55, 0.7), (0.8, 0.4), (1, 0.2)],
                       [(0, 0.04), (0.04, 0.22), (0.15, 0.52), (0.35, 0.72), (0.55, 0.62), (0.8, 0.32), (1, 0.18)],
                       [(0, 0.08), (0.05, 0.45), (0.2, 0.75), (0.4, 0.82), (0.65, 0.6), (1, 0.2)]),
                  56, 36, paint)
    orange = ((0.80, 0.40, 0.22), 0.4)
    red = ((0.78, 0.14, 0.08), 0.4)

    def fin(a, b, point):
        return tint(orange, rays(a, 4, 0.12))

    def dorsal(a, b, point):
        return blend(fin(a, b, point), red, 1.0 - art.smoothstep(0.0, 0.3, a))

    def caudal(a, b, point):
        return blend(fin(a, b, point), red, art.smoothstep(0.6, 0.95, abs(2.0 * a - 1.0)) * art.smoothstep(0.3, 0.8, b))

    fish.median_fin(0.46, 0.58, lambda a: art.lerp(0.22, 0.05, a), lambda a: 0.4, dorsal)
    fish.median_fin(0.6, 0.74, lambda a: art.lerp(0.25, 0.06, a), lambda a: 0.3, fin, top=False)
    fish.paired_fins(0.17, -0.35, 0.065, 0.02, 0.0, 28.0, 10.0, fin)
    fish.paired_fins(0.4, -0.85, 0.05, 0.012, 0.0, 12.0, 30.0, fin, cols=3, rows=3)
    fish.caudal_fin(-0.475, -0.36, 0.95, caudal)
    fish.eyes(0.36, 0.12, 0.04, (0.70, 0.50, 0.20))
    return fish.finish()


def otocinclus(spec):
    fish = Fish(spec)
    back = ((0.42, 0.38, 0.26), 0.5)
    stripe = ((0.17, 0.13, 0.08), 0.45)
    belly = ((0.86, 0.83, 0.72), 0.5)

    def paint(t, h, point):
        blotch = art.smoothstep(0.1, 0.4, art.fbm(Vector(point) * 18.0 + art.seed_offset(53), 3))
        color = tint(back, 1.0 - 0.3 * blotch)
        color = blend(color, belly, art.smoothstep(-0.45, -0.7, h))
        color = blend(color, stripe, band(h, -0.32, 0.36, 0.08) * band(t, 0.0, 1.0, 0.01))
        color = tint(color, 1.0 - 0.25 * gill(t, h, 0.18))
        return tint(color, mottle(point, 59, 35.0, 0.05))

    fish.add_body(Body(spec, 0.47, -0.2,
                       [(0, 0.12), (0.05, 0.4), (0.18, 0.62), (0.38, 0.68), (0.62, 0.5), (1, 0.24)],
                       [(0, 0.15), (0.05, 0.32), (0.18, 0.42), (0.38, 0.42), (0.62, 0.34), (1, 0.2)],
                       [(0, 0.15), (0.05, 0.55), (0.2, 0.76), (0.4, 0.72), (0.65, 0.5), (1, 0.2)],
                       bottom_power=4.0),
                  40, 32, paint)
    clear = ((0.56, 0.54, 0.46), 0.4)

    def fin(a, b, point):
        return tint(clear, rays(a, 3, 0.12))

    def caudal(a, b, point):
        spot = 1.0 - art.smoothstep(0.12, 0.3, math.hypot(2.0 * a - 1.0, b - 0.15))
        return blend(tint(clear, rays(a, 5, 0.12)), stripe, spot)

    fish.median_fin(0.34, 0.44, lambda a: art.lerp(0.26, 0.05, a), lambda a: 0.3, fin, cols=6, rows=4)
    fish.median_fin(0.7, 0.78, lambda a: art.lerp(0.18, 0.05, a), lambda a: 0.12, fin, top=False, cols=4, rows=3)
    fish.paired_fins(0.16, -0.7, 0.085, 0.025, 0.0, 50.0, 8.0, fin)
    fish.paired_fins(0.42, -0.85, 0.05, 0.015, 0.0, 30.0, 14.0, fin, cols=3, rows=3)
    fish.caudal_fin(-0.475, -0.44, 0.9, caudal)
    fish.eyes(0.37, 0.4, 0.028, (0.45, 0.40, 0.20))
    return fish.finish()


def kribensis(spec):
    fish = Fish(spec)
    body_color = ((0.76, 0.64, 0.42), 0.4)
    back = ((0.50, 0.42, 0.30), 0.5)
    stripe = ((0.17, 0.13, 0.10), 0.45)
    belly = ((0.85, 0.78, 0.62), 0.45)
    cherry = ((0.80, 0.22, 0.42), 0.35)
    gill_spot = ((0.62, 0.66, 0.32), 0.3)

    def paint(t, h, point):
        color = blend(body_color, back, art.smoothstep(0.5, 0.9, h))
        color = blend(color, belly, art.smoothstep(-0.3, -0.55, h))
        color = blend(color, cherry, art.smoothstep(-0.3, -0.55, h) * band(t, 0.28, 0.62, 0.06))
        color = blend(color, stripe, band(h, -0.2, 0.3, 0.06) * band(t, 0.0, 1.0, 0.01))
        color = blend(color, gill_spot, 1.0 - art.smoothstep(0.02, 0.05, math.hypot(t - 0.2, (h + 0.1) * 0.2)))
        color = tint(color, 1.0 - 0.3 * gill(t, h, 0.22))
        return tint(color, mottle(point, 67, 30.0, 0.05))

    fish.add_body(Body(spec, 0.475, -0.19,
                       [(0, 0.04), (0.04, 0.25), (0.15, 0.52), (0.35, 0.64), (0.6, 0.58), (0.85, 0.4), (1, 0.26)],
                       [(0, 0.04), (0.04, 0.2), (0.15, 0.45), (0.35, 0.56), (0.6, 0.5), (0.85, 0.34), (1, 0.22)],
                       [(0, 0.08), (0.05, 0.45), (0.2, 0.75), (0.4, 0.8), (0.65, 0.62), (1, 0.25)]),
                  40, 32, paint)
    clear = ((0.62, 0.52, 0.36), 0.4)
    gold = ((0.92, 0.76, 0.22), 0.3)
    dark = ((0.07, 0.06, 0.06), 0.4)

    def dorsal(a, b, point):
        color = blend(tint(clear, rays(a, 7, 0.12)), gold, art.smoothstep(0.7, 0.95, b))
        for centre in (0.72, 0.88):
            distance = math.hypot((a - centre) * 2.5, b - 0.5)
            color = blend(color, gold, 1.0 - art.smoothstep(0.16, 0.22, distance))
            color = blend(color, dark, 1.0 - art.smoothstep(0.08, 0.14, distance))
        return color

    def caudal(a, b, point):
        spots = band(math.fmod(b * 4.0, 1.0), 0.3, 0.6, 0.08) * band(math.fmod(a * 6.0, 1.0), 0.3, 0.7, 0.1) * art.smoothstep(0.45, 0.6, a)
        return blend(tint(clear, rays(a, 5, 0.12)), dark, 0.7 * spots)

    def anal(a, b, point):
        return blend(tint(clear, rays(a, 5, 0.12)), ((0.45, 0.5, 0.75), 0.35), art.smoothstep(0.75, 1.0, b))

    def pelvic(a, b, point):
        return blend(cherry, ((0.4, 0.5, 0.8), 0.3), art.smoothstep(0.0, 0.25, 1.0 - a) * 0.8)

    fish.median_fin(0.18, 1.0, lambda a: art.lerp(0.2, 0.34, a), lambda a: 0.1 + 0.6 * a ** 3, dorsal, cols=14)
    fish.median_fin(0.62, 1.0, lambda a: art.lerp(0.22, 0.34, a), lambda a: 0.1 + 0.6 * a ** 3, anal, top=False, cols=8)
    fish.paired_fins(0.28, -0.85, 0.09, 0.015, 0.0, 10.0, 34.0, pelvic, cols=3, rows=4, shape=lambda a: 0.6 + 0.4 * a)
    fish.paired_fins(0.2, -0.3, 0.06, 0.025, 0.0, 24.0, 8.0, lambda a, b, p: tint(clear, rays(a, 3, 0.1)))
    fish.caudal_fin(-0.46, -0.478, 0.85, caudal, rounded=True)
    fish.eyes(0.37, 0.12, 0.033, (0.75, 0.55, 0.20))
    return fish.finish()


SPECIES = {
    "species.neon_tetra": ("SM_Fish_NeonTetra", neon_tetra),
    "species.bronze_corydoras": ("SM_Fish_BronzeCorydoras", bronze_corydoras),
    "species.pearl_gourami": ("SM_Fish_PearlGourami", pearl_gourami),
    "species.harlequin_rasbora": ("SM_Fish_HarlequinRasbora", harlequin_rasbora),
    "species.otocinclus": ("SM_Fish_Otocinclus", otocinclus),
    "species.kribensis": ("SM_Fish_Kribensis", kribensis),
}


# --- Main ----------------------------------------------------------------------------------------

def species_entries():
    with open(os.path.join(art.REPO_ROOT, "Data", "species.json"), encoding="utf-8") as handle:
        return json.load(handle)["species"]


def main():
    options = art.arguments(os.path.join("Art", "Export", "Fish"), "MakeFish")
    art.reset_scene()
    entries = {entry["id"]: entry for entry in species_entries()}
    unknown = set(SPECIES) - set(entries)
    if unknown:
        raise art.ArtError(f"Data/species.json has no species {', '.join(sorted(unknown))}")
    without = set(entries) - set(SPECIES)
    if without:
        print(f"[AQUARIA] No art for {', '.join(sorted(without))}: drawn as the placeholder.")
    made = []
    for species_id, (name, build) in SPECIES.items():
        if options["only"] and name not in options["only"]:
            continue
        spec = Spec(entries[species_id], name)
        builder = build(spec)
        builder.check_envelope(name)
        worst = builder.worst_bound
        obj = builder.to_object(name)
        result = art.export(obj, options["out"], SHAPE, {
            "species": species_id, "material": MATERIAL,
            "length_cm": spec.length_cm, "height_ratio": spec.height, "width_ratio": spec.width, "tail_swing_deg": spec.swing_deg,
            "bend_head": BEND_HEAD, "bend_tail": BEND_TAIL, "bend_wave": BEND_WAVE})
        triangles = sum(len(p.vertices) - 2 for p in obj.data.polygons)
        print(f"[AQUARIA] {name}: {result}; {len(obj.data.vertices)} vertices, {triangles} triangles; "
              f"nearest the swim's bounds {-worst[0]:.4f} of its length inside ({worst[1]})")
        made.append(name)
    if options["only"]:
        missing = options["only"] - set(made)
        if missing:
            raise art.ArtError(f"no such mesh: {', '.join(sorted(missing))}")
    for index, name in enumerate(made):
        bpy.data.objects[name].location.x = index * 1.2
    art.save_blend(options["blend"])
    print(f"[AQUARIA] MakeFish OK: {len(made)} meshes")


try:
    main()
except Exception as error:  # pylint: disable=broad-except
    print(f"[AQUARIA] MakeFish FAILED: {error}")
    import traceback
    traceback.print_exc()
    sys.exit(1)
