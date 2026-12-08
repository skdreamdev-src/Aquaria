"""Make AQUARIA's equipment meshes (M41): the bodies of the filters, the heater, the light, the air
pump and its stone, and the feeder, in place of the cylinders the layouts draw.

Run headless through Scripts/RunBlender.ps1:
    powershell -ExecutionPolicy Bypass -File Scripts/RunBlender.ps1 -Script Scripts/Art/Blender/MakeEquipment.py
It writes Art/Export/Equipment/<name>.fbx and .json, and Saved/Art/MakeEquipment.blend to look at
(--out and --blend change them; --only SM_EQ_HeaterTube,... makes only those).

Each mesh replaces one cylinder of a layout (Source/Aquaria/Public/Tank/*Layout.h,
AquariaFilterComponent.h) and stays inside it: the engine's cylinder, radius 50 cm and 100 cm long
along Z, centred, which the layout's transform (ToCylinderTransform) stretches to the part's radius
and length. So the swim obstacles, the fit checks and the saves, which are measured from the
layouts, do not change. The meshes are authored in that cylinder's own frame ("upright": X, Y across,
Z along; aquaria_art.py maps it to Blender's axes). A part lying along the tank's width (the light
bar, the air pump, the air stone, the feeder's drum, a hang-on-back box) is turned so that its Z runs
along the tank's +Y: its +Y then points down and its X is the tank's depth, so its underside is
authored at +Y.

A body is narrower than its cylinder where its shape is boxy, so where it meets something (the glass,
the rim, the shelf, a pipe the layout starts at the cylinder's edge) a small piece reaches out to the
cylinder's edge: the internal filter's outlet housing, the hang-on-back's rail against the glass and
its intake socket, the light bar's end brackets, the air pump's feet and its air outlet.

The material (M_AquariaEquipment) colours each part from its instance's look (AquariaEquipmentLook:
the model's body colour, a hose's or a glass tube's finish) and multiplies it by the vertex colour:
white keeps the look, greys shade grooves, slots, clips and dials. The vertex alpha is unused (1).

Every shape is a few numbers below. Logs "[AQUARIA] MakeEquipment OK" when every mesh was made and
checked.
"""

import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aquaria_art as art  # noqa: E402  (after the path is set)

SHAPE = "upright"
# The vertex colour's alpha, which the equipment's material does not read: set_color stores
# (roughness - ROUGHNESS_MIN) / (ROUGHNESS_MAX - ROUGHNESS_MIN), so ROUGHNESS_MAX keeps it at 1.
ALPHA_ROUGHNESS = art.ROUGHNESS_MAX
# Inside the cylinder with room for rounding: no vertex beyond this radius or half-length.
LIMIT = 0.4995


def shade_color(value):
    return (value, value, value)


# --- Building blocks -------------------------------------------------------------------------

def fill(builder, rings, caps, cap_shade):
    """fill_tube, then the grey of the cap hubs it added."""
    before = set(builder.bm.verts)
    art.fill_tube(builder, rings, closed_start=caps[0], closed_end=caps[1])
    for vert in builder.bm.verts:
        if vert not in before:
            builder.set_color(vert, shade_color(cap_shade), ALPHA_ROUGHNESS)


def revolve(builder, profile, segments, radial=None, shade=None, caps=(True, True), cap_shade=1.0):
    """A body of revolution about Z. profile: (z, radius) pairs from bottom to top. radial(theta, z)
    scales the radius (ribs, knurls); shade(theta, z, index) gives the vertex's grey (1 = the look)."""
    rings = []
    for index, (z, radius) in enumerate(profile):
        ring = []
        for k in range(segments):
            theta = 2.0 * math.pi * k / segments
            r = radius * (radial(theta, z) if radial else 1.0)
            r = min(r, LIMIT)
            vert = builder.bm.verts.new(Vector((r * math.cos(theta), r * math.sin(theta), z)))
            builder.set_color(vert, shade_color(shade(theta, z, index) if shade else 1.0), ALPHA_ROUGHNESS)
            ring.append(vert)
        rings.append(ring)
    fill(builder, rings, caps, cap_shade)
    return rings


def superellipse(t, half_x, half_y, power, center_y=0.0, center_x=0.0):
    """A point on a rounded rectangle (power 2: an ellipse; higher: squarer), across X and Y."""
    c, s = math.cos(t), math.sin(t)
    x = center_x + half_x * math.copysign(abs(c) ** (2.0 / power), c)
    y = center_y + half_y * math.copysign(abs(s) ** (2.0 / power), s)
    return x, y


def extrude(builder, section, stations, segments, shade=None, caps=(True, True), cap_shade=1.0):
    """A body along Z with a cross-section across X and Y. section(t, z) -> (x, y); stations: the z
    values (bottom to top) and a scale of the section at each, for rounded ends. shade(t, z, x, y)."""
    rings = []
    for z, scale in stations:
        ring = []
        for k in range(segments):
            t = 2.0 * math.pi * k / segments
            x, y = section(t, z)
            x, y = x * scale, y * scale
            reach = math.hypot(x, y)
            if reach > LIMIT:
                x, y = x * LIMIT / reach, y * LIMIT / reach
            vert = builder.bm.verts.new(Vector((x, y, z)))
            builder.set_color(vert, shade_color(shade(t, z, x, y) if shade else 1.0), ALPHA_ROUGHNESS)
            ring.append(vert)
        rings.append(ring)
    fill(builder, rings, caps, cap_shade)
    return rings


def rounded_ends(z0, z1, rounding, steps=4, inner=()):
    """Stations from z0 to z1 whose section shrinks to 0.82 over `rounding` at each end (a soft
    edge), with the extra z values in `inner` between."""
    stations = []
    for k in range(steps + 1):
        a = k / steps
        stations.append((z0 + rounding * (1.0 - math.cos(a * math.pi / 2.0)), 0.82 + 0.18 * math.sin(a * math.pi / 2.0)))
    for z in inner:
        if z0 + rounding < z < z1 - rounding:
            stations.append((z, 1.0))
    for k in range(steps, -1, -1):
        a = k / steps
        stations.append((z1 - rounding * (1.0 - math.cos(a * math.pi / 2.0)), 0.82 + 0.18 * math.sin(a * math.pi / 2.0)))
    return sorted(stations)


def peg(builder, center, axis, rings, shade, stretch=(1.0, 1.0), segments=12):
    """A small round piece (a foot, a socket, a nipple) along one axis ('x', 'y' or 'z') from the
    point `center`: rings of (offset along the axis, radius), closed at the last ring (the first is
    buried in the body). stretch scales the radius across the two other axes (in their order x, y,
    z), so a piece on a part not as long as it is wide is still round in the tank."""
    index = "xyz".index(axis)
    across = [k for k in range(3) if k != index]
    built = []
    for offset, radius in rings:
        ring = []
        for k in range(segments):
            a = 2.0 * math.pi * k / segments
            co = list(center)
            co[index] += offset
            co[across[0]] += radius * stretch[0] * math.cos(a)
            co[across[1]] += radius * stretch[1] * math.sin(a)
            vert = builder.bm.verts.new(Vector(co))
            builder.set_color(vert, shade_color(shade), ALPHA_ROUGHNESS)
            ring.append(vert)
        built.append(ring)
    fill(builder, built, (False, True), shade)


def band(z, z0, z1, soft=0.004):
    """1 inside [z0, z1], 0 outside, softened over `soft`."""
    return art.smoothstep(z0 - soft, z0 + soft, z) * (1.0 - art.smoothstep(z1 - soft, z1 + soft, z))


# --- The heater ------------------------------------------------------------------------------

def heater_tube():
    """The glass tube (EAquariaHeaterPart::Tube): a rounded foot, the element's coil showing
    through the glass as a darker spiral, and a rubber collar under the head."""
    b = art.Builder(SHAPE)
    profile = []
    for k in range(7):  # the rounded foot
        a = k / 6.0
        profile.append((-0.5 + 0.06 * (1.0 - math.cos(a * math.pi / 2.0)), 0.18 + 0.29 * math.sin(a * math.pi / 2.0)))
    z = profile[-1][0]
    while z < 0.40:
        z = min(z + 0.02, 0.40)
        profile.append((z, 0.47))
    for z, r in ((0.41, 0.5), (0.5, 0.5)):  # the collar, as wide as the cylinder
        profile.append((z, r))

    def shade(theta, z, _index):
        if z > 0.405:
            return 0.32  # rubber collar
        if -0.36 < z < 0.30:
            # The coil: a spiral of 26 turns, read through the glass.
            phase = (z * 26.0 + theta / (2.0 * math.pi)) % 1.0
            return 0.62 + 0.3 * abs(phase - 0.5) * 2.0
        return 1.0

    revolve(b, profile, 28, shade=shade, cap_shade=0.9)
    return b


def heater_head():
    """The thermostat head (Head): a body with a chamfered top and a knurled dial on it."""
    b = art.Builder(SHAPE)
    profile = [(-0.5, 0.44), (-0.42, 0.5), (0.05, 0.5), (0.14, 0.44), (0.18, 0.40), (0.20, 0.34), (0.40, 0.34), (0.47, 0.30), (0.5, 0.22)]

    def radial(theta, z):
        return 1.0 - (0.06 if z > 0.19 and (theta * 24.0 / (2.0 * math.pi)) % 1.0 < 0.5 else 0.0)

    def shade(theta, z, _index):
        if z > 0.19:
            mark = (theta / (2.0 * math.pi)) % 1.0 < 0.04  # the dial's mark
            return 0.95 if mark else 0.55
        if 0.05 < z < 0.19:
            return 0.8
        return 1.0

    revolve(b, profile, 48, radial=radial, shade=shade, cap_shade=0.5)
    return b


# --- The canister filter ---------------------------------------------------------------------

def canister_body():
    """The canister (Canister, first part): a foot, a ribbed body and two clip bands at the top."""
    b = art.Builder(SHAPE)
    zs = [-0.5, -0.47, -0.44] + [(-0.42 + 0.84 * k / 20.0) for k in range(21)] + [0.44, 0.47, 0.5]
    radii = {-0.5: 0.44, -0.47: 0.46, -0.44: 0.48, 0.44: 0.49, 0.47: 0.48, 0.5: 0.46}

    def radial(theta, z):
        if -0.42 <= z <= 0.36:
            rib = (theta * 32.0 / (2.0 * math.pi)) % 1.0
            return 0.965 + 0.035 * (1.0 if 0.2 < rib < 0.55 else 0.0)
        return 1.0

    def shade(theta, z, _index):
        if z < -0.43:
            return 0.45  # foot
        if z > 0.36:
            # The clips: dark bands at two places round the top.
            clip = math.cos(2.0 * theta) > 0.75
            return 0.4 if clip else 0.8
        rib = (theta * 32.0 / (2.0 * math.pi)) % 1.0
        return 1.0 if 0.2 < rib < 0.55 else 0.82

    profile = [(z, radii.get(round(z, 2), 0.5)) for z in zs]
    revolve(b, profile, 64, radial=radial, shade=shade, cap_shade=0.5)
    return b


def canister_head():
    """The pump head (Canister, second part): a lid rising to a priming button, with a seam."""
    b = art.Builder(SHAPE)
    profile = [(-0.5, 0.5), (-0.38, 0.5), (-0.34, 0.47), (-0.30, 0.5), (-0.05, 0.49), (0.10, 0.46), (0.22, 0.40),
               (0.30, 0.32), (0.34, 0.22), (0.36, 0.20), (0.46, 0.19), (0.5, 0.14)]

    def shade(_theta, z, _index):
        if -0.37 < z < -0.31:
            return 0.35  # seam
        if z > 0.35:
            return 0.6   # priming button
        return 1.0

    revolve(b, profile, 48, shade=shade, cap_shade=0.55)
    return b


def strainer():
    """An intake strainer (a canister's or a hang-on-back's first Intake part): a slotted cage
    with a closed, rounded foot."""
    b = art.Builder(SHAPE)
    profile = [(-0.5, 0.3), (-0.48, 0.42), (-0.45, 0.48)]
    z = -0.42
    while z < 0.42:
        profile.append((z, 0.5))
        z += 0.03
    profile += [(0.44, 0.5), (0.48, 0.44), (0.5, 0.36)]

    def radial(theta, z):
        slot = -0.4 < z < 0.38 and (theta * 16.0 / (2.0 * math.pi)) % 1.0 < 0.45
        return 0.86 if slot else 1.0

    def shade(theta, z, _index):
        slot = -0.4 < z < 0.38 and (theta * 16.0 / (2.0 * math.pi)) % 1.0 < 0.45
        return 0.28 if slot else 1.0

    revolve(b, profile, 64, radial=radial, shade=shade, cap_shade=0.8)
    return b


# --- The internal filter, the sponge filter, the hang-on-back box -------------------------------

def internal_body():
    """An internal filter's body (its Intake part): a rounded box with intake slots below and the
    motor's housing above."""
    b = art.Builder(SHAPE)

    def section(t, _z):
        return superellipse(t, 0.35, 0.35, 5.0)

    def shade(t, z, x, y):
        if z > 0.22:
            return 0.78 if z < 0.26 else 1.0  # seam, then the motor's housing
        slot = -0.42 < z < 0.12 and ((z + 0.5) * 22.0) % 1.0 < 0.45 and min(abs(x), abs(y)) < 0.27
        return 0.3 if slot else 0.92

    inner = [(-0.42 + k * 0.0227) for k in range(25)] + [0.2, 0.22, 0.26, 0.3]
    extrude(b, section, rounded_ends(-0.5, 0.5, 0.04, inner=inner), 40, shade=shade, cap_shade=0.9)

    # The outlet's housing on the front (-X), out to the cylinder's edge, where the layout starts
    # the outlet nozzle: 2 cm under the top (z 0.39 on an 18 cm body; the nozzle 0.8 cm round).
    def housing(t, _z):
        return superellipse(t, 0.09, 0.15, 4.0, center_x=-0.41)

    extrude(b, housing, [(0.31, 1.0), (0.47, 1.0)], 32, shade=lambda *_: 0.85, cap_shade=0.85)
    return b


def sponge():
    """A sponge filter's sponge (its Intake part): deep rings, a porous surface and a plastic cap."""
    b = art.Builder(SHAPE)
    off = art.seed_offset(41)
    profile = [(-0.5, 0.4), (-0.48, 0.46)]
    z = -0.46
    while z < 0.40:
        groove = 0.5 - 0.5 * math.cos((z + 0.46) / 0.86 * 5.0 * 2.0 * math.pi)  # five deep rings
        profile.append((z, 0.5 - 0.09 * groove))
        z += 0.0215
    profile += [(0.42, 0.44), (0.44, 0.42), (0.5, 0.40)]

    def radial(theta, z):
        if z > 0.41:
            return 1.0
        p = Vector((math.cos(theta) * 3.0, math.sin(theta) * 3.0, z * 6.0)) + off
        return 1.0 - 0.035 * art.fbm01(p, 3)

    def shade(theta, z, index):
        if z > 0.41:
            return 0.55  # cap
        p = Vector((math.cos(theta) * 6.0, math.sin(theta) * 6.0, z * 12.0)) + off
        groove = profile[index][1] < 0.44
        return (0.72 if groove else 0.92) + 0.08 * art.fbm(p, 2)

    revolve(b, profile, 48, radial=radial, shade=shade, cap_shade=0.6)
    return b


def hang_on_box():
    """A hang-on-back filter's box (HangOnBody), lying along the tank's width: taller than deep, a
    lid along its top (-Y) and a vent stripe on the lid; a rail along its glass side (-X) that rests
    against the back glass, and the socket on the lid where the intake tube comes down into it."""
    b = art.Builder(SHAPE)

    def section(t, _z):
        return superellipse(t, 0.30, 0.40, 6.0)

    def shade(_t, z, x, y):
        if y < -0.33:
            return 0.62 if abs(x) < 0.12 and -0.4 < z < 0.4 else 0.85  # lid, vent stripe
        if -0.33 <= y < -0.29:
            return 0.4  # the lid's seam
        return 1.0

    inner = [(-0.46 + k * 0.046) for k in range(21)]
    extrude(b, section, rounded_ends(-0.5, 0.5, 0.03, inner=inner), 40, shade=shade, cap_shade=0.85)

    # The rail against the back glass: the layout hangs the box's cylinder on the glass's outer face.
    def rail(t, _z):
        return superellipse(t, 0.10, 0.07, 4.0, center_x=-0.40)

    extrude(b, rail, [(-0.46, 1.0), (0.46, 1.0)], 24, shade=lambda *_: 0.35, cap_shade=0.35)
    # The intake's socket: the tube comes down to the top of the cylinder over the box's middle,
    # a quarter of the box's length from its right end (z 0.25). 0.9 cm round on a 12 cm x 22 cm box.
    peg(b, (0.0, -0.37, 0.25), "y", [(0.0, 0.075), (-0.105, 0.075), (-0.12, 0.06)], 0.4, stretch=(1.0, 12.0 / 22.0))
    return b


# --- The light, the air pump and its stone, the feeder --------------------------------------------

def light_bar():
    """The light bar (LightBar), lying along the tank's width: a slim body, darker along its top
    (-Y), the LEDs' diffuser underneath (+Y) and darker end caps; under each end a bracket down to
    the rim, on the side glass or on the arm the layout runs from there to the glass."""
    b = art.Builder(SHAPE)

    def section(t, _z):
        return superellipse(t, 0.47, 0.16, 6.0)

    def shade(_t, z, x, y):
        if abs(z) > 0.47:
            return 0.45  # end caps
        if y > 0.12 and abs(x) < 0.38:
            return 1.0  # the diffuser
        if y < -0.12:
            return 0.62  # the top
        return 0.75

    inner = [(-0.47 + k * 0.047) for k in range(21)] + [-0.475, 0.475]
    extrude(b, section, rounded_ends(-0.5, 0.5, 0.025, inner=inner), 64, shade=shade, cap_shade=0.45)

    # The brackets: from inside the bar down to the cylinder's bottom (the rim), over its last 6%.
    def bracket(t, _z):
        return superellipse(t, 0.15, 0.20, 4.0, center_y=0.30)

    for z0, z1 in ((-0.4995, -0.44), (0.44, 0.4995)):
        extrude(b, bracket, [(z0, 1.0), (z1, 1.0)], 32, shade=lambda *_: 0.35, cap_shade=0.35)
    return b


def air_pump_body():
    """The air pump (PumpBody), lying along the tank's width: a rounded body on four feet that
    stand on the shelf (+Y, the cylinder's bottom), a vent across its top (-Y) and the air outlet in
    the middle of its back (+X), where the layout brings the airline in from behind the tank."""
    b = art.Builder(SHAPE)

    def section(t, z):
        x, y = superellipse(t, 0.44, 0.30, 3.2, center_y=0.05)
        return x, y

    def shade(_t, z, x, y):
        if y < -0.20 and abs(z) < 0.25:
            return 0.55 if (z * 30.0) % 1.0 < 0.5 else 0.75  # vent slots
        if y > 0.32:
            return 0.7
        return 1.0

    extrude(b, section, rounded_ends(-0.44, 0.44, 0.08, steps=5, inner=[(-0.3 + k * 0.1) for k in range(7)]), 48, shade=shade, cap_shade=0.9)
    # The feet: four short studs under the body, down to the cylinder's bottom. Round on a pump
    # 6 cm across and 9 cm long (PumpRadiusCm, PumpLengthCm).
    for fx in (-0.1, 0.1):
        for fz in (-0.28, 0.28):
            peg(b, (fx, 0.30, fz), "y", [(0.0, 0.05), (0.15, 0.05), (0.175, 0.04)], 0.25, stretch=(1.0, 6.0 / 9.0), segments=10)
    # The air outlet: a nipple from the middle of its back.
    peg(b, (0.40, 0.0, 0.0), "x", [(0.0, 0.06), (0.065, 0.06), (0.065, 0.075), (0.09, 0.065)], 0.6, stretch=(1.0, 6.0 / 9.0))
    return b


def air_stone():
    """The air stone (AirStone), lying along the tank's width: a porous cylinder with rounded ends
    and the airline's connector at its -Z end."""
    b = art.Builder(SHAPE)
    off = art.seed_offset(57)
    profile = []
    for k in range(5):
        a = k / 4.0
        profile.append((-0.42 + 0.05 * (1.0 - math.cos(a * math.pi / 2.0)), 0.36 + 0.12 * math.sin(a * math.pi / 2.0)))
    z = profile[-1][0]
    while z < 0.44:
        z = min(z + 0.04, 0.44)
        profile.append((z, 0.48))
    profile += [(0.47, 0.44), (0.5, 0.34)]

    def radial(theta, z):
        p = Vector((math.cos(theta) * 4.0, math.sin(theta) * 4.0, z * 8.0)) + off
        cell, _ = art.cells(p)
        return 1.0 - 0.06 * art.smoothstep(0.0, 0.35, 0.35 - cell)

    def shade(theta, z, _index):
        p = Vector((math.cos(theta) * 4.0, math.sin(theta) * 4.0, z * 8.0)) + off
        cell, _ = art.cells(p)
        return 0.7 + 0.3 * art.smoothstep(0.05, 0.4, cell)

    revolve(b, profile, 40, radial=radial, shade=shade, cap_shade=0.75)
    # The connector: a short spigot from the -Z end.
    rings = []
    for z, r in ((-0.43, 0.12), (-0.47, 0.12), (-0.47, 0.09), (-0.5, 0.09)):
        ring = []
        for k in range(12):
            a = 2.0 * math.pi * k / 12
            vert = b.bm.verts.new(Vector((r * math.cos(a), r * math.sin(a), z)))
            b.set_color(vert, shade_color(0.5), ALPHA_ROUGHNESS)
            ring.append(vert)
        rings.append(ring)
    rings.reverse()
    fill(b, rings, (True, False), 0.5)
    return b


def feeder_drum():
    """The feeder (Drum), lying along the tank's width: the motor's housing with a dial at the -Z
    end, and the food drum turning beside it, ribbed, with its opening underneath (+Y)."""
    b = art.Builder(SHAPE)

    def housing(t, _z):
        return superellipse(t, 0.44, 0.44, 4.0)

    def housing_shade(_t, z, x, y):
        if z < -0.47 and math.hypot(x, y) < 0.22:
            return 0.6  # the dial on its end
        return 1.0

    extrude(b, housing, rounded_ends(-0.5, -0.12, 0.04, inner=[-0.4, -0.3, -0.2]), 48, shade=housing_shade, cap_shade=0.6)

    profile = [(-0.12, 0.30), (-0.10, 0.40)]
    z = -0.08
    while z < 0.46:
        profile.append((z, 0.42))
        z += 0.03
    profile += [(0.48, 0.40), (0.5, 0.32)]

    def radial(theta, z):
        rib = (theta * 12.0 / (2.0 * math.pi)) % 1.0 < 0.12
        return 1.04 if rib and -0.08 < z < 0.46 else 1.0

    def shade(theta, z, _index):
        opening = abs(theta - math.pi / 2.0) < 0.35 and 0.05 < z < 0.38  # +Y: underneath
        if opening:
            return 0.2
        rib = (theta * 12.0 / (2.0 * math.pi)) % 1.0 < 0.12
        return 0.95 if rib else 0.8

    revolve(b, profile, 48, radial=radial, shade=shade, cap_shade=0.8)
    return b


# --- Main ----------------------------------------------------------------------------------

# name, the part it draws (for the record and ImportArt), its builder, hard edges (degrees or None)
MESHES = [
    ("SM_EQ_HeaterTube", "heater.tube", heater_tube, None),
    ("SM_EQ_HeaterHead", "heater.head", heater_head, 60.0),
    ("SM_EQ_CanisterBody", "filter.canister.body", canister_body, 60.0),
    ("SM_EQ_CanisterHead", "filter.canister.head", canister_head, 60.0),
    ("SM_EQ_Strainer", "filter.strainer", strainer, 60.0),
    ("SM_EQ_InternalBody", "filter.internal.body", internal_body, 60.0),
    ("SM_EQ_Sponge", "filter.sponge", sponge, None),
    ("SM_EQ_HangOnBox", "filter.hang_on.box", hang_on_box, 60.0),
    ("SM_EQ_LightBar", "light.bar", light_bar, 60.0),
    ("SM_EQ_AirPumpBody", "air_pump.body", air_pump_body, 60.0),
    ("SM_EQ_AirStone", "air_pump.stone", air_stone, None),
    ("SM_EQ_FeederDrum", "feeder.drum", feeder_drum, 60.0),
]


def main():
    options = art.arguments(os.path.join("Art", "Export", "Equipment"), "MakeEquipment")
    art.reset_scene()
    made = []
    for name, part, build, sharp in MESHES:
        if options["only"] and name not in options["only"]:
            continue
        builder = build()
        worst = builder.check_envelope(name)
        builder.check_outward(name)
        obj = builder.to_object(name, sharp_angle=sharp)
        result = art.export(obj, options["out"], SHAPE, {"part": part, "material": "equipment"})
        triangles = sum(len(p.vertices) - 2 for p in obj.data.polygons)
        print(f"[AQUARIA] {name}: {result}; {len(obj.data.vertices)} vertices, {triangles} triangles; "
              f"inside its cylinder" + (f" (to {worst:.4f})" if worst > 0.0 else ""))
        made.append(name)
    if options["only"]:
        missing = options["only"] - set(made)
        if missing:
            raise art.ArtError(f"no such mesh: {', '.join(sorted(missing))}")
    for index, name in enumerate(made):
        bpy.data.objects[name].location.x = index * 1.3
    art.save_blend(options["blend"])
    print(f"[AQUARIA] MakeEquipment OK: {len(made)} meshes")


try:
    main()
except Exception as error:  # pylint: disable=broad-except
    print(f"[AQUARIA] MakeEquipment FAILED: {error}")
    import traceback
    traceback.print_exc()
    sys.exit(1)
