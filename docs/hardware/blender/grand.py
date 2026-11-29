"""The short grand: the front of a baby grand, cut off short at the back (see ../README.md).

Ported from the three.js model (grand-model.html, retired; see git history), in its coordinates: x = width (bass on the
left), y = up, z = towards the player, in metres. The front of the arms and the keyslip is at
z = FRONT. kit.py turns these into Blender's axes.
"""

import math
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from typing import Any

import bpy

from kit import (
    Group,
    Mesh,
    Params,
    Parts,
    Path2D,
    Report,
    SchemaEntry,
    StateEntry,
    Vec2,
    Vec3,
    box_part,
    cylinder_part,
    dome_x_part,
    extrude_x_part,
    frustum_part,
    lathe_x_part,
    set_rotation,
    show,
)

NAME = "grand"
TITLE = "Short grand"

# Every design dimension, in centimetres, degrees or percent: [folder, key, label, default, min,
# max, step, unit]. Derived dimensions are not parameters: they show in the report.
SCHEMA: list[SchemaEntry] = [
    ["Case", "width", "Width", 148, 135, 170, 0.1, "cm"],
    ["Case", "totalDepth", "Total depth (arm fronts to back)", 61, 50, 91.4, 0.1, "cm"],
    ["Case", "rimAboveKeys", "Rim top above the key tops", 24.8, 15, 40, 0.1, "cm"],
    ["Case", "rimThickness", "Rim thickness", 2.5, 1.5, 6, 0.1, "cm"],
    ["Case", "keybedThickness", "Keybed and bottom thickness", 2.5, 1.5, 5, 0.1, "cm"],
    ["Case", "wallGap", "Gap to the wall", 7.6, 0, 40, 0.1, "cm"],
    ["Bent side", "bendStart", "Straight part behind the case front", 19.5, 0, 40, 0.1, "cm"],
    ["Bent side", "bentInset", "How far it bends in (at the back)", 22, 0, 70, 0.1, "cm"],
    ["Bent side", "bentCurve", "Curve fullness", 45, 10, 90, 1, "%"],
    ["Bent side", "tailRadius", "Back corner radius", 12, 3, 40, 0.1, "cm"],
    ["Arms and keyslip", "armDepth", "Arms reach out in front of the case by", 17.5, 8, 30, 0.1, "cm"],
    ["Arms and keyslip", "cheekWidth", "Arm width", 6.5, 3, 12, 0.1, "cm"],
    ["Arms and keyslip", "armRise", "Arm top above the key tops", 2.5, 0, 8, 0.1, "cm"],
    ["Arms and keyslip", "armRound", "Arm front rounding (radius)", 3, 0.2, 6, 0.1, "cm"],
    ["Arms and keyslip", "armCove", "Curve where the arm meets the case front", 5, 0.5, 12, 0.1, "cm"],
    ["Arms and keyslip", "keyslipThickness", "Keyslip thickness", 1.8, 1, 3, 0.1, "cm"],
    ["Arms and keyslip", "keyslipBelowKeys", "Keyslip top below the key tops", 0.8, 0, 3, 0.1, "cm"],
    ["Fallboard", "fallboardThickness", "Board thickness", 1.8, 1, 3, 0.1, "cm"],
    ["Fallboard", "fallboardFlapThickness", "Front flap thickness", 1.5, 0.8, 3, 0.1, "cm"],
    ["Fallboard", "fallboardClearance", "Clearance over the black keys", 1, 0.3, 4, 0.1, "cm"],
    ["Fallboard", "fallboardBackGap", "Gap behind the key backs (open)", 0.5, 0, 4, 0.1, "cm"],
    ["Lid", "lidThickness", "Thickness", 2.2, 1, 5, 0.1, "cm"],
    ["Lid", "lidOverhang", "Overhang at the sides and back", 0.8, 0, 4, 0.1, "cm"],
    ["Lid", "frontStripDepth", "Fixed strip in front of the lid (depth)", 14, 6, 25, 0.1, "cm"],
    ["Lid", "frontBoardHeight", "Board under the strip front edge (height)", 6, 0, 15, 0.1, "cm"],
    ["Lid", "frontBoardThickness", "Board under the strip: thickness", 1.8, 1, 3, 0.1, "cm"],
    ["Lid", "lidOpenAngle", "Opening on its prop", 32, 10, 50, 0.5, "°"],
    ["Music desk", "deskWidth", "Width", 84, 40, 120, 0.1, "cm"],
    ["Music desk", "deskHeight", "Height", 28, 15, 40, 0.1, "cm"],
    ["Music desk", "deskThickness", "Thickness", 2, 1, 4, 0.1, "cm"],
    ["Music desk", "deskSlant", "Lean-back", 14, 0, 30, 0.5, "°"],
    ["Music desk", "deskSetback", "Lip front behind the strip front edge", 1, 0, 10, 0.1, "cm"],
    ["Music desk", "deskLipHeight", "Music shelf (lip) height", 2, 0.5, 5, 0.1, "cm"],
    ["Music desk", "deskLipDepth", "Music shelf (lip) depth", 3, 1, 8, 0.1, "cm"],
    ["Legs and casters", "legBlockSize", "Leg block size", 13, 6, 20, 0.1, "cm"],
    ["Legs and casters", "legBlockHeight", "Leg block height", 6, 0, 12, 0.1, "cm"],
    ["Legs and casters", "legTop", "Leg size at the top", 10, 4, 16, 0.1, "cm"],
    ["Legs and casters", "legBottom", "Leg size at the bottom", 6, 3, 15, 0.1, "cm"],
    ["Legs and casters", "frontLegInset", "Front legs: centre in from the sides", 9, 3, 25, 0.1, "cm"],
    ["Legs and casters", "frontLegSetback", "Front legs: centre behind the arm fronts", 19, 3, 40, 0.1, "cm"],
    ["Legs and casters", "rearLegX", "Rear leg: centre from the middle (+ treble)", -10, -60, 40, 0.1, "cm"],
    ["Legs and casters", "rearLegInset", "Rear leg: centre in from the back", 8, 4, 30, 0.1, "cm"],
    ["Legs and casters", "casterDiameter", "Caster wheel diameter", 4.4, 1, 8, 0.1, "cm"],
    ["Legs and casters", "casterWheelWidth", "Caster wheels width (both)", 5.1, 0.4, 8, 0.1, "cm"],
    ["Lyre", "lyreSetback", "Pedal box front behind the arm fronts", 24, 0, 45, 0.1, "cm"],
    ["Lyre", "lyreBoxWidth", "Pedal box width", 26, 20, 50, 0.1, "cm"],
    ["Lyre", "lyreBoxHeight", "Pedal box height", 6, 4, 12, 0.1, "cm"],
    ["Lyre", "lyreBoxDepth", "Pedal box depth", 12, 8, 25, 0.1, "cm"],
    ["Lyre", "lyreBoxLift", "Pedal box height off the floor", 2, 0, 6, 0.1, "cm"],
    ["Lyre", "lyrePostSpacing", "Posts: outside width", 20, 10, 45, 0.1, "cm"],
    ["Lyre", "lyrePostWidth", "Post width", 3.5, 1.5, 8, 0.1, "cm"],
    ["Lyre", "lyrePostDepth", "Post depth", 3, 1.5, 8, 0.1, "cm"],
    ["Lyre", "braceReach", "Brace reaches back by", 15, 5, 40, 0.1, "cm"],
    ["Pedals", "pedalSpacing", "Spacing (centre to centre)", 9.1, 4, 12, 0.1, "cm"],
    ["Pedals", "pedalHeight", "Height above the floor", 5.5, 2, 12, 0.1, "cm"],
    ["Pedals", "pedalSetback", "Lever start (behind the box front)", 1.2, 0, 5, 0.1, "cm"],
    ["Pedals", "pedalTilt", "Tilt (pad up)", 3.9, 0, 15, 0.1, "°"],
    ["Pedals", "pedalLength", "Length", 11.1, 8, 20, 0.1, "cm"],
    ["Pedals", "pedalLeverWidth", "Width at the hinge end", 0.8, 0.3, 4, 0.1, "cm"],
    ["Pedals", "pedalWaistAt", "Waist from the hinge end", 1, 0.3, 10, 0.1, "cm"],
    ["Pedals", "pedalWaistWidth", "Waist width", 2.2, 0.8, 4, 0.1, "cm"],
    ["Pedals", "pedalWidestAt", "Widest point from the hinge end", 8.9, 4, 18, 0.1, "cm"],
    ["Pedals", "pedalPadWidth", "Foot pad width (widest)", 4.1, 2, 6, 0.1, "cm"],
    ["Pedals", "pedalThickness", "Thickness", 1, 0.3, 2.5, 0.1, "cm"],
    ["Pedals", "pedalEdgeRound", "Top edge rounding (radius)", 0.3, 0.05, 1.2, 0.05, "cm"],
    ["Pedals", "pedalBottomEdgeRound", "Bottom edge rounding (radius)", 0.07, 0.02, 1.2, 0.01, "cm"],
    ["Pedals", "pedalCrown", "Crown (top domed across)", 0.1, 0, 0.6, 0.05, "cm"],
    ["Pedals", "pedalToeDrop", "Toe curls down by", 0.2, 0, 2, 0.05, "cm"],
    ["Pedals", "pedalToeLength", "Toe curl length", 2.4, 0.5, 6, 0.1, "cm"],
    ["Pedals", "pedalSlotWidth", "Slot width", 21, 10, 40, 0.1, "cm"],
    ["Pedals", "pedalSlotHeight", "Slot height", 2.5, 1, 6, 0.1, "cm"],
    ["Keyboard (controller)", "keyTop", "Key top height", 72, 65, 85, 0.1, "cm"],
    ["Keyboard (controller)", "keyboardHeight", "Height (keybed to key tops)", 8, 4, 15, 0.1, "cm"],
    ["Keyboard (controller)", "controllerWidth", "Body width", 132, 120, 145, 0.1, "cm"],
    ["Keyboard (controller)", "controllerDepth", "Body depth", 34, 20, 45, 0.1, "cm"],
    ["Keyboard (controller)", "keyRangeWidth", "Width of the 88 keys", 122, 115, 130, 0.1, "cm"],
    ["Keyboard (controller)", "keySetback", "Key fronts behind the arm fronts", 2.2, 0, 20, 0.1, "cm"],
    ["Keyboard (controller)", "whiteKeyLength", "White key length", 15, 10, 18, 0.1, "cm"],
    ["Keyboard (controller)", "whiteKeyHeight", "White key height", 2.2, 1, 3, 0.1, "cm"],
    ["Keyboard (controller)", "blackKeyLength", "Black key length", 9.5, 6, 12, 0.1, "cm"],
    ["Keyboard (controller)", "blackKeyRise", "Black keys above the white keys", 1.2, 0.5, 2, 0.1, "cm"],
    ["Keyboard (controller)", "controllerBackRise", "Back section above the white keys", 0.3, 0, 5, 0.1, "cm"],
    ["Speakers (firing down)", "speakerWidth", "Width", 20, 10, 35, 0.1, "cm"],
    ["Speakers (firing down)", "speakerDepth", "Depth (front to back)", 18, 10, 35, 0.1, "cm"],
    ["Speakers (firing down)", "speakerHeight", "Height", 20, 10, 32, 0.1, "cm"],
    ["Speakers (firing down)", "speakerLeftX", "Left one: centre from the middle", -50, -70, 0, 0.1, "cm"],
    ["Speakers (firing down)", "speakerRightX", "Right one: centre from the middle", 14, 0, 70, 0.1, "cm"],
    ["Speakers (firing down)", "speakerBack", "Gap from the back", 1, 0, 30, 0.1, "cm"],
    ["Speakers (firing down)", "wooferDiameter", "Driver diameter", 13, 5, 20, 0.1, "cm"],
    ["Electronics", "pcLeft", "PC left edge (from the centre)", -38, -75, 40, 0.1, "cm"],
    ["Electronics", "pcWidth", "PC width", 35.6, 5, 50, 0.1, "cm"],
    ["Electronics", "pcHeight", "PC height (standing on its edge)", 25.4, 3, 45, 0.1, "cm"],
    ["Electronics", "pcDepth", "PC depth (front to back)", 7.6, 3, 35, 0.1, "cm"],
    ["Electronics", "pcBackGap", "PC gap from the back", 0.5, 0, 30, 0.1, "cm"],
    ["Electronics", "ampLeft", "Amp left edge (from the centre)", -36, -75, 70, 0.1, "cm"],
    ["Electronics", "ampWidth", "Amp width", 13, 5, 30, 0.1, "cm"],
    ["Electronics", "ampHeight", "Amp height", 4, 1, 15, 0.1, "cm"],
    ["Electronics", "ampDepth", "Amp depth", 12.5, 5, 30, 0.1, "cm"],
    ["Electronics", "ampBack", "Amp gap from the back", 9, 0, 40, 0.1, "cm"],
    ["Electronics", "interfaceLeft", "Interface left edge (from the centre)", -20, -75, 70, 0.1, "cm"],
    ["Electronics", "interfaceWidth", "Interface width", 18, 5, 30, 0.1, "cm"],
    ["Electronics", "interfaceHeight", "Interface height", 4.5, 1, 15, 0.1, "cm"],
    ["Electronics", "interfaceDepth", "Interface depth", 10, 5, 30, 0.1, "cm"],
    ["Electronics", "interfaceBack", "Interface gap from the back", 9, 0, 40, 0.1, "cm"],
    ["On the music desk", "phoneWidth", "Phone width", 7.4, 5, 10, 0.1, "cm"],
    ["On the music desk", "phoneHeight", "Phone height", 16, 10, 20, 0.1, "cm"],
    ["On the music desk", "tabletWidth", "Tablet width (landscape)", 25, 15, 35, 0.1, "cm"],
    ["On the music desk", "tabletHeight", "Tablet height (landscape)", 17.8, 10, 25, 0.1, "cm"],
    ["On the music desk", "pageWidth", "Sheet music page width", 21.5, 15, 30, 0.1, "cm"],
    ["On the music desk", "pageHeight", "Sheet music page height", 28, 20, 35, 0.1, "cm"],
]

# The view switches for the moving parts: [key, label, [(value, label), ...], default].
STATES: list[StateEntry] = [
    ["fallboard", "Fallboard", [("OPEN", "Open"), ("CLOSED", "Closed")], "OPEN"],
    ["lid", "Lid", [("CLOSED", "Closed"), ("OPEN", "Open on its prop")], "CLOSED"],
    ["desk", "Music desk", [("UP", "Up"), ("DOWN", "Folded down")], "UP"],
    [
        "on_desk",
        "On the music desk",
        [("NOTHING", "Nothing"), ("PHONE", "Phone"), ("TABLET", "Tablet"), ("MUSIC", "Sheet music")],
        "PHONE",
    ],
]

FRONT = 0.3
SLOT_GAP = 0.008  # the pedal slot starts this far below the pedals' underside


@dataclass
class Box:
    """A box-shaped item in the case (a speaker, the PC ...): its name, its label in the checks, and
    its extent, in plan (x, z) and height (y)."""

    name: str
    label: str
    x0: float
    x1: float
    z0: float
    z1: float
    y0: float = 0.0
    y1: float = 0.0


@dataclass
class Leg:
    """Where a leg stands, in plan."""

    name: str
    x: float
    z: float


def clamp(v: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, v))


# ---------- Plan helpers ----------


def case_outline(P: Params, L: dict[str, float], off: float, front_z: float) -> list[Vec2]:
    """The case outline in plan, as points (x, z), from the front of the bass side back along the
    spine, across the back, round the back corner and along the bent side to its front.
    off > 0 offsets it inwards (the rim's inside), off < 0 outwards (the lid's overhang)."""
    W2, BACK, Z_BEND, XR, TAIL_R = L["W2"], L["BACK"], L["Z_BEND"], L["XR"], L["TAIL_R"]
    pts = [(-W2 + off, front_z), (-W2 + off, BACK + off)]
    cx, cz, r = XR - TAIL_R, BACK + TAIL_R, max(0.001, TAIL_R - off)
    for k in range(17):
        a = -math.pi / 2 + math.pi / 2 * k / 16
        pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    # The bent side: an S-curve from the back corner forward to the straight part, leaving and
    # arriving straight along the case.
    length = Z_BEND - cz
    if length > 0.005:
        p0, p1 = (XR, cz), (XR, cz + P.bentCurve * length)
        p2, p3 = (W2, Z_BEND - P.bentCurve * length), (W2, Z_BEND)
        for k in range(1, 41):
            t = k / 40
            u = 1 - t
            bx = u**3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t**3 * p3[0]
            bz = u**3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t**3 * p3[1]
            dx = 3 * u * u * (p1[0] - p0[0]) + 6 * u * t * (p2[0] - p1[0]) + 3 * t * t * (p3[0] - p2[0])
            dz = 3 * u * u * (p1[1] - p0[1]) + 6 * u * t * (p2[1] - p1[1]) + 3 * t * t * (p3[1] - p2[1])
            ln = math.hypot(dx, dz) or 1
            pts.append((bx - dz / ln * off, bz + dx / ln * off))  # inwards: left of the direction of travel
    pts.append((W2 - off, front_z))
    return pts


def clip_z(poly: Sequence[Vec2], zc: float, keep_below: bool) -> list[Vec2]:
    """The part of a polygon on one side of the line z = zc: below it (z <= zc) or above it."""

    def inside(p: Vec2) -> bool:
        return p[1] <= zc if keep_below else p[1] >= zc

    out: list[Vec2] = []
    for i, a in enumerate(poly):
        b = poly[(i + 1) % len(poly)]
        if inside(a):
            out.append(a)
        if inside(a) != inside(b):
            t = (zc - a[1]) / (b[1] - a[1])
            out.append((a[0] + (b[0] - a[0]) * t, zc))
    return out


def x_range_at(poly: Sequence[Vec2], z: float) -> tuple[float, float]:
    """The polygon's extent across (x) along the line z."""
    lo, hi = math.inf, -math.inf
    for i, a in enumerate(poly):
        b = poly[(i + 1) % len(poly)]
        if (a[1] - z) * (b[1] - z) > 0 or a[1] == b[1]:
            continue
        x = a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1])
        lo, hi = min(lo, x), max(hi, x)
    return lo, hi


def inside_by(poly: Sequence[Vec2], p: Vec2) -> float:
    """How far a point is inside a polygon (negative: outside)."""
    x, z = p
    inside, d = False, math.inf
    j = len(poly) - 1
    for i in range(len(poly)):
        (xi, zi), (xj, zj) = poly[i], poly[j]
        if (zi > z) != (zj > z) and x < (xj - xi) * (z - zi) / (zj - zi) + xi:
            inside = not inside
        ex, ez = xj - xi, zj - zi
        t = clamp(((x - xi) * ex + (z - zi) * ez) / ((ex * ex + ez * ez) or 1), 0, 1)
        d = min(d, math.hypot(x - xi - t * ex, z - zi - t * ez))
        j = i
    return d if inside else -d


def rect_inside_by(poly: Sequence[Vec2], r: Box) -> float:
    """How far a rectangle (in plan) is inside a polygon: the worst point along its edges."""
    m = math.inf
    for k in range(21):
        t = k / 20
        x, z = r.x0 + (r.x1 - r.x0) * t, r.z0 + (r.z1 - r.z0) * t
        m = min(
            m,
            inside_by(poly, (x, r.z0)),
            inside_by(poly, (x, r.z1)),
            inside_by(poly, (r.x0, z)),
            inside_by(poly, (r.x1, z)),
        )
    return m


def centroid(poly: Sequence[Vec2]) -> Vec2:
    a = cx = cz = 0.0
    for i, (x0, z0) in enumerate(poly):
        x1, z1 = poly[(i + 1) % len(poly)]
        c = x0 * z1 - x1 * z0
        a += c
        cx += (x0 + x1) * c
        cz += (z0 + z1) * c
    return cx / (3 * a), cz / (3 * a)


# ---------- Pedals ----------


def pedal_half_width(P: Params, s: float) -> float:
    """The pedal's half-width at distance s from the hinge end (top view)."""
    L = P.pedalLength
    waist_at = min(P.pedalWaistAt, L - 0.02)
    widest_at = clamp(P.pedalWidestAt, waist_at + 0.005, L - 0.01)

    def smooth(a: float, b: float, t: float) -> float:
        return a + (b - a) * t * t * (3 - 2 * t)  # flat at both ends

    if s <= waist_at:
        return smooth(P.pedalLeverWidth / 2, P.pedalWaistWidth / 2, s / waist_at)
    if s <= widest_at:
        return smooth(P.pedalWaistWidth / 2, P.pedalPadWidth / 2, (s - waist_at) / (widest_at - waist_at))
    # Toe: a superellipse, a little fuller than a semicircle.
    t, n = min(1, (s - widest_at) / (L - widest_at)), 2.4
    return P.pedalPadWidth / 2 * float(max(0.0, 1 - t**n) ** (1 / n))


def pedal_mesh(P: Params) -> tuple[Mesh, list[Vec2]]:
    """A pedal, built like the casting: a rounded rim profile swept all the way round the top-view
    outline, then a top that steps inward in rings and domes gently to the middle.

    Returned in the pedal's coordinates as the model uses them: x across, y up (its underside at
    y = 0), z towards the player (the hinge end at z = 0, the toe at z = length). Also returns
    its UVs (brushed along the pedal)."""
    L, T = P.pedalLength, P.pedalThickness
    min_half = min(P.pedalLeverWidth, P.pedalWaistWidth) / 2
    R = clamp(P.pedalEdgeRound, 0.0003, min(T * 0.98 - 0.0002, min_half * 0.8))
    Rb = clamp(P.pedalBottomEdgeRound, 0.0002, min(T * 0.98 - R, min_half * 0.8))
    toe_start = L - P.pedalToeLength

    def drop(s: float) -> float:
        return (
            P.pedalToeDrop * ((s - toe_start) / P.pedalToeLength) ** 2 if s > toe_start and P.pedalToeLength > 0 else 0
        )

    BRASS_TILE = 0.25

    # 1. The outline (x, y = -distance from the hinge), resampled evenly by length.
    dense: list[Vec2] = []
    K = 1500
    for i in range(K + 1):
        sv = L * (1 - (1 - i / K) ** 2)
        dense.append((pedal_half_width(P, sv), -sv))
    for i in range(K - 1, -1, -1):
        sv = L * (1 - (1 - i / K) ** 2)
        dense.append((-pedal_half_width(P, sv), -sv))
    hw0 = pedal_half_width(P, 0)
    for i in range(1, 20):
        dense.append((-hw0 + 2 * hw0 * i / 20, 0))
    cum = [0.0]
    for i in range(1, len(dense) + 1):
        p, q = dense[i - 1], dense[i % len(dense)]
        cum.append(cum[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
    perim, M = cum[-1], 260
    outline: list[Vec2] = []
    i = 0
    for k in range(M):
        target = perim * k / M
        while cum[i + 1] < target:
            i += 1
        p, q = dense[i], dense[(i + 1) % len(dense)]
        t = (target - cum[i]) / ((cum[i + 1] - cum[i]) or 1)
        outline.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))

    # 2. Each outline point's outward normal and the middle line point its top rings end on.
    spine_end = max(P.pedalWidestAt, L - P.pedalPadWidth / 2)
    ring: list[dict[str, float]] = []
    for k, (x, y) in enumerate(outline):
        prev, nxt = outline[(k - 1) % M], outline[(k + 1) % M]
        tx, ty = nxt[0] - prev[0], nxt[1] - prev[1]
        tl = math.hypot(tx, ty) or 1
        tx, ty = tx / tl, ty / tl
        sy = clamp(-y, 0, spine_end)
        reach = max(R * 1.05, math.hypot(x, y + sy))
        ring.append({"x": x, "y": y, "nx": -ty, "ny": tx, "reach": reach, "spineY": -sy})

    # 3. The profile, from the underside round the rim to the top's innermost ring: each column
    #    gives, for an outline point, [inward offset, height] and, for the top rings, how far they
    #    run towards the middle line.
    ARC, RINGS = 8, 12
    Column = Callable[[dict[str, float]], tuple[float, float, float | None]]

    def crown(r: dict[str, float]) -> float:
        return P.pedalCrown * min(1, pedal_half_width(P, -r["spineY"]) / (P.pedalPadWidth / 2))

    def tilt(r: dict[str, float]) -> float:
        return math.atan(2 * crown(r) / max(1e-4, r["reach"] - R))

    def underside(r: dict[str, float]) -> tuple[float, float, float | None]:
        return Rb, 0, None

    def bottom_rim(a: float) -> Column:
        return lambda r: (Rb - Rb * math.cos(a), Rb - Rb * math.sin(a), None)

    def top_rim(f: float) -> Column:
        def col(r: dict[str, float]) -> tuple[float, float, float | None]:
            a = (math.pi / 2 - tilt(r)) * f
            return R - R * math.cos(a), T - R + R * math.sin(a), None

        return col

    def top_ring(f: float) -> Column:
        def col(r: dict[str, float]) -> tuple[float, float, float | None]:
            a = math.pi / 2 - tilt(r)
            d0, z0 = R - R * math.cos(a), T - R + R * math.sin(a)
            dome = 1 - (1 - f) ** 2
            return d0, z0 + (T + crown(r) - z0) * dome, f

        return col

    cols: list[Column] = [underside]
    cols += [bottom_rim(math.pi / 2 * (1 - k / ARC)) for k in range(1, ARC + 1)]
    cols += [top_rim(k / ARC) for k in range(ARC + 1)]
    cols += [top_ring(k / RINGS) for k in range(1, RINGS + 1)]
    C = len(cols)

    verts: list[Vec3] = []
    uvs: list[Vec2] = []
    faces: list[list[int]] = []
    for r in ring:
        for col in cols:
            d, z, f = col(r)
            x, y = r["x"] - r["nx"] * d, r["y"] - r["ny"] * d
            if f is not None:
                x += (0 - x) * f
                y += (r["spineY"] - y) * f
            zz = z - drop(-y)
            # Pedal (x, y = -forward, z = up) in model axes: x, up, towards the player.
            verts.append((x, zz, -y))
            uvs.append((x / BRASS_TILE, (zz - y) / BRASS_TILE))
    for k in range(M):
        for j in range(C - 1):
            ia, ib = k * C + j, k * C + j + 1
            ic, id_ = ((k + 1) % M) * C + j, ((k + 1) % M) * C + j + 1
            faces.append([ia, ib, id_, ic])
    # 4. The underside: one flat face. (The top needs none: its innermost ring lies on the
    #    middle line, where the two halves meet.)
    faces.append([k * C for k in range(M)])
    return Mesh().add(verts, faces), uvs


# ---------- The piano ----------


def build(P: Params, parts: Parts, root: Group) -> dict[str, Any]:
    """Builds the piano into `root` (a kit Group). Returns the positions the checks measure."""
    W2 = P.width / 2
    T = P.rimThickness
    BACK = FRONT - P.totalDepth  # back of the case (outside of the rim)
    KEY_Y = P.keyTop  # top of the white keys
    SHELF_TOP = KEY_Y - P.keyboardHeight  # top of the keybed, where the keyboard stands
    KB_BOTTOM = SHELF_TOP - P.keybedThickness  # underside of the keybed and the case bottom
    RIM_TOP = KEY_Y + P.rimAboveKeys  # top of the rim, where the lid sits
    CHEEK = P.cheekWidth
    KEY_FRONT = FRONT - P.keySetback
    KEY_BACK = KEY_FRONT - P.whiteKeyLength
    CASE_FRONT = FRONT - P.armDepth  # the case's front edge, above the arms
    ARM_TOP = KEY_Y + P.armRise
    KS_TOP = KEY_Y - P.keyslipBelowKeys  # the keyslip: a strip along the front of the keys
    KS_BACK = FRONT - P.keyslipThickness

    # The fallboard: a board hinged at its back, just above the black keys, with a flap hinged to
    # its front. Closed, the board lies over the keys and the flap hangs down onto the keyslip.
    # Open, the flap folds onto the board and the board swings up to stand behind the keys.
    FB_T, FL_T = P.fallboardThickness, P.fallboardFlapThickness
    FB_Y = KEY_Y + P.blackKeyRise + P.fallboardClearance  # the hinge line, the board's underside
    FB_Z = KEY_BACK - P.fallboardBackGap  # the open board's front face
    FL_Z = FRONT - P.keyslipThickness / 2 - FL_T / 2  # the closed flap's back face
    FB_LEN = FL_Z - FB_Z  # the board, hinge to flap
    FL_LEN = FB_Y + FB_T - KS_TOP  # the flap, board to keyslip
    FB_TOP_OPEN = FB_Y + FB_LEN
    CHEEK_BACK = FB_Z - FB_T - FL_T - 0.003  # the arms end just behind the open fallboard

    # ---------- The case in plan ----------
    XR = W2 - P.bentInset
    TAIL_R = min(P.tailRadius, P.totalDepth * 0.6, max(0.03, XR + W2 - 0.05))
    Z_BEND = min(CASE_FRONT - P.bendStart, CHEEK_BACK)
    L = dict(W2=W2, BACK=BACK, Z_BEND=Z_BEND, XR=XR, TAIL_R=TAIL_R)
    outer = case_outline(P, L, 0, CHEEK_BACK)
    inner = case_outline(P, L, T, CHEEK_BACK)

    case = root.collection_group("Case")

    # The rim: one band around the outline, open at the front, from the case bottom to the lid.
    parts.slab("rim", "wood", outer + inner[::-1], KB_BOTTOM, RIM_TOP, case)

    # The case bottom: the speakers fire down through round openings in it, covered by fabric.
    spk: list[Box] = []
    for i, x in enumerate((P.speakerLeftX, P.speakerRightX)):
        back = BACK + T + P.speakerBack
        spk.append(
            Box(
                name="speaker-right" if i else "speaker-left",
                label="Right speaker" if i else "Left speaker",
                x0=x - P.speakerWidth / 2,
                x1=x + P.speakerWidth / 2,
                z0=back,
                z1=back + P.speakerDepth,
                y0=SHELF_TOP,
                y1=SHELF_TOP + P.speakerHeight,
            )
        )
    HOLE_R = P.wooferDiameter / 2 + 0.005
    holes = []
    for sp in spk:
        cx, cz = (sp.x0 + sp.x1) / 2, (sp.z0 + sp.z1) / 2
        holes.append(
            [
                (cx + HOLE_R * math.cos(-2 * math.pi * k / 48), cz + HOLE_R * math.sin(-2 * math.pi * k / 48))
                for k in range(48)
            ]
        )
    parts.slab("case-bottom", "wood", inner, KB_BOTTOM, SHELF_TOP, case, holes)
    fabric = Mesh()
    for sp in spk:
        cx, cz = (sp.x0 + sp.x1) / 2, (sp.z0 + sp.z1) / 2
        fabric.add(*cylinder_part((cx, KB_BOTTOM + 0.0025, cz), (cx, KB_BOTTOM + 0.0055, cz), HOLE_R, seg=48))
    parts.add("speaker-fabric", "fabric", fabric, case)

    # The keybed between the arms, and the keyslip along its front edge (it lifts off, as on a
    # real piano, to slide the keyboard out).
    parts.box("keybed", "wood", (-W2 + CHEEK, KB_BOTTOM, CHEEK_BACK), (W2 - CHEEK, SHELF_TOP, FRONT), case)
    parts.box("keyslip", "wood", (-W2 + CHEEK, SHELF_TOP, KS_BACK), (W2 - CHEEK, KS_TOP, FRONT), case)

    # The arms (side view): a block at key level reaching out in front of the case, rounded at the
    # front, meeting the case's upright front edge in a hollow curve, as on a grand.
    ARM_R = min(P.armRound, (ARM_TOP - KB_BOTTOM) * 0.45, (FRONT - CASE_FRONT) * 0.45)
    COVE = min(P.armCove, (FRONT - CASE_FRONT) - ARM_R - 0.005, (RIM_TOP - ARM_TOP) * 0.8)
    arm = (
        Path2D(CHEEK_BACK, KB_BOTTOM)  # (z, y)
        .line_to(FRONT, KB_BOTTOM)
        .line_to(FRONT, ARM_TOP - ARM_R)
        .arc(FRONT - ARM_R, ARM_TOP - ARM_R, ARM_R, 0, math.pi / 2)
        .line_to(CASE_FRONT + COVE, ARM_TOP)
        .arc(CASE_FRONT + COVE, ARM_TOP + COVE, COVE, -math.pi / 2, -math.pi, clockwise=True)
        .line_to(CASE_FRONT, RIM_TOP)
        .line_to(CHEEK_BACK, RIM_TOP)
    ).points()
    parts.add("arm-left", "wood", extrude_x_part(arm, -W2, -W2 + CHEEK), case)
    parts.add("arm-right", "wood", extrude_x_part(arm, W2 - CHEEK, W2), case)

    # ---------- Fallboard ----------
    FBW = W2 - CHEEK - 0.002
    fallboard = case.sub("fallboard hinge", at=(0, FB_Y, FB_Z))
    parts.box("fallboard", "wood", (-FBW, 0, 0), (FBW, FB_T, FB_LEN), fallboard)
    parts.box("fallboard-flap-closed", "wood", (-FBW, FB_T - FL_LEN, FB_LEN), (FBW, FB_T, FB_LEN + FL_T), fallboard)
    parts.box("fallboard-flap-open", "wood", (-FBW, FB_T, FB_LEN - FL_LEN), (FBW, FB_T + FL_T, FB_LEN), fallboard)

    # ---------- Fixed front strip, front board and music desk ----------
    # The case top is fixed at the front: a strip from the case front back to the hinged lid, with
    # a board under its front edge that comes down to just above the open fallboard. Behind the
    # board a dark panel closes off the inside, where a grand shows its action.
    LID_T = P.lidThickness
    DESK_Y = RIM_TOP + LID_T
    LID_FRONT = CASE_FRONT - P.frontStripDepth
    top_outline = case_outline(P, L, -P.lidOverhang, CHEEK_BACK)
    strip_front = CASE_FRONT + P.lidOverhang
    strip = clip_z(
        clip_z(
            [(-W2 - P.lidOverhang, strip_front), *top_outline[1:-1], (W2 + P.lidOverhang, strip_front)],
            strip_front,
            True,
        ),
        LID_FRONT + 0.001,
        False,
    )
    parts.slab("front-strip", "wood", strip, RIM_TOP, DESK_Y, case)
    if P.frontBoardHeight > 0.002:
        parts.box(
            "front-board",
            "wood",
            (-W2 + CHEEK, RIM_TOP - P.frontBoardHeight, CASE_FRONT - P.frontBoardThickness),
            (W2 - CHEEK, RIM_TOP, CASE_FRONT),
            case,
        )
    cavity = x_range_at(inner, CHEEK_BACK - 0.005)
    parts.box(
        "key-cavity-back", "wood-dark", (cavity[0], FB_Y, CHEEK_BACK - 0.012), (cavity[1], RIM_TOP, CHEEK_BACK), case
    )

    # The music desk stands on the strip, leaning back, with a music shelf (lip) along its foot.
    # It is hinged along its back edge: it folds back to lie flat on the strip and the lid.
    DESK_Z = CASE_FRONT - P.deskSetback - P.deskLipDepth - P.deskThickness  # the hinge, at the board's back
    desk = case.sub("music-desk hinge", at=(0, DESK_Y, DESK_Z))
    parts.box("music-desk", "wood", (-P.deskWidth / 2, 0, 0), (P.deskWidth / 2, P.deskHeight, P.deskThickness), desk)
    parts.box(
        "music-desk-lip",
        "wood",
        (-P.deskWidth / 2, 0, P.deskThickness),
        (P.deskWidth / 2, P.deskLipHeight, P.deskThickness + P.deskLipDepth),
        desk,
    )
    # Its support: two bars on its back, braced against the strip while the desk is up.
    SUP_H = P.deskHeight * 0.4
    sup_top = (SUP_H * math.cos(P.deskSlant), DESK_Z - SUP_H * math.sin(P.deskSlant))
    sup_foot = max(sup_top[1] - SUP_H * 0.35, LID_FRONT + 0.01)
    support = Mesh()
    for s in (-1, 1):
        x = s * P.deskWidth * 0.32
        support.add(*cylinder_part((x, DESK_Y + sup_top[0], sup_top[1]), (x, DESK_Y + 0.006, sup_foot), 0.006))
    parts.add("music-desk-support", "wood", support, case)

    # On the desk: a phone, a tablet or sheet music, standing on the lip and leaning on the desk.
    DEV_Z = P.deskThickness + 0.002

    def device(name: str, w: float, h: float, bezel: float) -> None:
        d = desk.sub(name, at=(0, P.deskLipHeight, DEV_Z))
        parts.box(f"{name}-body", "device", (-w / 2, 0, 0), (w / 2, h, 0.008), d)
        parts.box(f"{name}-screen", "screen", (-w / 2 + bezel, bezel, 0.008), (w / 2 - bezel, h - bezel, 0.0085), d)

    device("phone", P.phoneWidth, P.phoneHeight, 0.003)
    device("tablet", P.tabletWidth, P.tabletHeight, 0.008)
    music = desk.sub("sheet-music", at=(0, P.deskLipHeight, DEV_Z))
    for s, side in ((-1, "left"), (1, "right")):
        page = music.sub(f"page-{side} hinge")
        assert page.empty is not None
        page.empty.rotation_euler[2] = s * -0.12  # turned about the upright, opening like a book
        parts.box(
            f"page-{side}",
            "paper",
            (min(0, s * P.pageWidth), 0, 0.0015),
            (max(0, s * P.pageWidth), P.pageHeight, 0.0045),
            page,
        )

    # ---------- Lid ----------
    # One piece behind the fixed strip, hinged along the spine (the bass side) as on a grand, and
    # opening on a prop that stands on the treble side of the rim.
    lid_outline = clip_z(top_outline, LID_FRONT - 0.001, True)
    HX = -W2 - P.lidOverhang  # the lid's hinge line, along the spine
    lid = case.sub("lid hinge", at=(HX, RIM_TOP, 0))
    parts.slab("lid", "wood", [(x - HX, z) for x, z in lid_outline], 0, LID_T, lid)
    PROP_Z = LID_FRONT - 0.08
    prop_x = x_range_at(outer, PROP_Z)[1] - T / 2
    prop_d = prop_x - HX - 0.03  # where it meets the lid, measured from the hinge
    tip = (HX + prop_d * math.cos(P.lidOpenAngle), RIM_TOP + prop_d * math.sin(P.lidOpenAngle))
    parts.rod("lid-prop", "wood", 0.011, (prop_x, RIM_TOP, PROP_Z), (tip[0], tip[1], PROP_Z), case)

    # ---------- Legs and casters ----------
    # Three tapered square legs, as on a grand, each under a leg block: two under the arms, set
    # back, and one at the back, each on a brass twin-wheel caster.
    D, WW = P.casterDiameter, P.casterWheelWidth
    FORK_T, FORK_GAP, TOP_GAP, BRIDGE_T, SWIVEL_H, PLATE_T = 0.0015, 0.0005, 0.0015, 0.0025, 0.0008, 0.002
    CASTER_H = D + TOP_GAP + BRIDGE_T + SWIVEL_H + PLATE_T
    legs = [
        Leg("front-left", -W2 + P.frontLegInset, FRONT - P.frontLegSetback),
        Leg("front-right", W2 - P.frontLegInset, FRONT - P.frontLegSetback),
        Leg("back", P.rearLegX, BACK + P.rearLegInset),
    ]
    LEG_TOP_Y = KB_BOTTOM - P.legBlockHeight
    BS = P.legBlockSize / 2
    legs_group = root.collection_group("Legs and casters")
    for leg in legs:
        parts.add(
            f"leg-{leg.name}",
            "wood",
            frustum_part(leg.x, leg.z, CASTER_H, LEG_TOP_Y, P.legBottom / 2, P.legTop / 2),
            legs_group,
        )
        if P.legBlockHeight > 0.002:
            parts.box(
                f"leg-block-{leg.name}",
                "wood",
                (leg.x - BS, LEG_TOP_Y, leg.z - BS),
                (leg.x + BS, KB_BOTTOM, leg.z + BS),
                legs_group,
            )

    # Casters: two wheels side by side, a horn-shaped fork whose axle trails behind the swivel,
    # domed axle caps, a swivel race and a plate under the leg. Each caster is one object.
    AXLE_Z, AXLE_Y = -0.3 * D, D / 2
    fork_x = WW / 2 + FORK_GAP
    plate_y = CASTER_H - PLATE_T
    swivel_y = plate_y - SWIVEL_H
    top_y = swivel_y - BRIDGE_T
    GROOVE = WW * 0.08
    wheel_w = (WW - GROOVE) / 2
    e = min(wheel_w / 2, D / 2) * 0.45
    tyre = [(0.0, -wheel_w / 2)]
    for k in range(7):
        a = math.pi / 2 * k / 6
        tyre.append((D / 2 - e + e * math.sin(a), -wheel_w / 2 + e - e * math.cos(a)))
    for k in range(7):
        a = math.pi / 2 * k / 6
        tyre.append((D / 2 - e + e * math.cos(a), wheel_w / 2 - e + e * math.sin(a)))
    tyre.append((0.0, wheel_w / 2))
    rb, zf = 0.3 * D, 0.42 * D
    zb = AXLE_Z - 0.75 * rb
    horn = (
        Path2D(zb, top_y)  # (z, y)
        .line_to(zf, top_y)
        .quad_to(zf, AXLE_Y + rb * 0.4, AXLE_Z + rb, AXLE_Y)
        .arc(AXLE_Z, AXLE_Y, rb, 0, -math.pi, clockwise=True)
        .quad_to(zb, AXLE_Y + rb * 0.6, zb, top_y)
    ).points()
    race_r = min(0.42 * D, P.legBottom / 2)
    for leg in legs:
        c = Mesh()

        def at(p: Vec3, leg: Leg = leg) -> Vec3:
            return (leg.x + p[0], p[1], leg.z + p[2])

        for s in (-1, 1):
            wx = s * (GROOVE / 2 + wheel_w / 2)
            c.add(*lathe_x_part([(r, -a) for r, a in tyre], at((wx, AXLE_Y, AXLE_Z))))
            x0 = fork_x if s > 0 else -fork_x - FORK_T
            hv, hf = extrude_x_part(horn, x0, x0 + FORK_T)
            c.add([at(v) for v in hv], hf)
            c.add(*dome_x_part(D * 0.14, at((s * (fork_x + FORK_T), AXLE_Y, AXLE_Z)), s))
            c.add(
                *cylinder_part(
                    at((s * (fork_x - FORK_GAP), AXLE_Y, AXLE_Z)), at((s * fork_x, AXLE_Y, AXLE_Z)), D * 0.13, seg=28
                )
            )
        c.add(
            *cylinder_part(
                at((-(fork_x + FORK_T), AXLE_Y, AXLE_Z)), at((fork_x + FORK_T, AXLE_Y, AXLE_Z)), D * 0.06, seg=20
            )
        )
        c.add(*cylinder_part(at((-GROOVE / 2, AXLE_Y, AXLE_Z)), at((GROOVE / 2, AXLE_Y, AXLE_Z)), D * 0.1, seg=24))
        c.add(*box_part(at((-fork_x - FORK_T, top_y, zb)), at((fork_x + FORK_T, swivel_y, zf))))
        c.add(*cylinder_part(at((0, swivel_y, 0)), at((0, swivel_y + SWIVEL_H, 0)), race_r, race_r * 0.85, seg=32))
        c.add(
            *box_part(
                at((-P.legBottom / 2, plate_y, -P.legBottom / 2)),
                at((P.legBottom / 2, plate_y + PLATE_T, P.legBottom / 2)),
            )
        )
        parts.add(f"caster-{leg.name}", "brass-smooth", c, legs_group)

    # ---------- Lyre and pedals ----------
    # A modern, simple lyre: a pedal box near the floor, two straight posts up to a block under the
    # keybed, and a brace running back up to the case bottom.
    lyre = root.collection_group("Lyre and pedals")
    BOX_FRONT = FRONT - P.lyreSetback
    BOX_BACK = BOX_FRONT - P.lyreBoxDepth
    BOX_Y0, BOX_Y1 = P.lyreBoxLift, P.lyreBoxLift + P.lyreBoxHeight
    BOX_MID = (BOX_FRONT + BOX_BACK) / 2
    parts.box(
        "pedal-box", "wood", (-P.lyreBoxWidth / 2, BOX_Y0, BOX_BACK), (P.lyreBoxWidth / 2, BOX_Y1, BOX_FRONT), lyre
    )
    TOP_BLOCK = 0.025
    PW, PD, PX = P.lyrePostWidth, P.lyrePostDepth, P.lyrePostSpacing / 2
    parts.box(
        "lyre-top",
        "wood",
        (-PX - 0.01, KB_BOTTOM - TOP_BLOCK, BOX_MID - PD / 2 - 0.01),
        (PX + 0.01, KB_BOTTOM, BOX_MID + PD / 2 + 0.01),
        lyre,
    )
    for s, side in ((-1, "left"), (1, "right")):
        xa, xb = s * (PX - PW), s * PX
        parts.box(
            f"lyre-post-{side}",
            "wood",
            (min(xa, xb), BOX_Y1, BOX_MID - PD / 2),
            (max(xa, xb), KB_BOTTOM - TOP_BLOCK, BOX_MID + PD / 2),
            lyre,
        )
    parts.rod(
        "lyre-brace", "wood", 0.008, (0, BOX_Y1 - 0.01, BOX_BACK + 0.01), (0, KB_BOTTOM, BOX_BACK - P.braceReach), lyre
    )
    # The pedals come out of a dark slot in the box's front, each hinged at its back end.
    pedal, pedal_uvs = pedal_mesh(P)
    for i, n in enumerate(("soft", "middle", "sustain")):
        hinge = lyre.sub(
            f"pedal-{n} hinge",
            at=((i - 1) * P.pedalSpacing, P.pedalHeight, BOX_FRONT - P.pedalSetback),
            rx=-P.pedalTilt,
        )
        parts.add(f"pedal-{n}", "brass", Mesh().add(pedal.verts, pedal.faces), hinge, uvs=pedal_uvs)
    SLOT_Y0 = P.pedalHeight - SLOT_GAP
    parts.box(
        "pedal-slot",
        "rubber",
        (-P.pedalSlotWidth / 2, SLOT_Y0, BOX_FRONT - 0.002),
        (P.pedalSlotWidth / 2, SLOT_Y0 + P.pedalSlotHeight, BOX_FRONT + 0.001),
        lyre,
    )

    # ---------- Gear (rough placeholder sizes: check real specs before building) ----------
    gear = root.collection_group("Gear")
    for sp in spk:
        parts.box(sp.name, "speaker", (sp.x0, sp.y0 + 0.001, sp.z0), (sp.x1, sp.y1, sp.z1), gear)
        cx, cz = (sp.x0 + sp.x1) / 2, (sp.z0 + sp.z1) / 2
        parts.add(
            f"{sp.name}-cone",
            "cone",
            cylinder_part((cx, SHELF_TOP - 0.009, cz), (cx, SHELF_TOP + 0.001, cz), P.wooferDiameter / 2, seg=32),
            gear,
        )

    # The keyboard controller on the keybed: a body and 88 keys. Its back slides under the fallboard.
    KEYS_W = P.keyRangeWidth
    WHITE_LEN, WHITE_H = P.whiteKeyLength, P.whiteKeyHeight
    BLACK_LEN, BLACK_H = P.blackKeyLength, P.blackKeyRise
    CTRL_W = P.controllerWidth
    CTRL_TOP = KEY_Y + P.controllerBackRise
    LIP_TOP = KEY_Y - WHITE_H - 0.004
    CTRL_FRONT = KEY_FRONT + 0.003
    ctrl_back_z = CTRL_FRONT - P.controllerDepth
    body = Mesh()
    body.add(*box_part((-CTRL_W / 2, SHELF_TOP, ctrl_back_z), (CTRL_W / 2, LIP_TOP, CTRL_FRONT)))
    body.add(*box_part((-CTRL_W / 2, LIP_TOP, ctrl_back_z), (CTRL_W / 2, CTRL_TOP, KEY_FRONT - WHITE_LEN)))
    body.add(*box_part((-CTRL_W / 2, LIP_TOP, KEY_FRONT - WHITE_LEN), (-KEYS_W / 2, CTRL_TOP, CTRL_FRONT)))
    body.add(*box_part((KEYS_W / 2, LIP_TOP, KEY_FRONT - WHITE_LEN), (CTRL_W / 2, CTRL_TOP, CTRL_FRONT)))
    parts.add("controller", "controller", body, gear)
    whites, blacks = Mesh(), Mesh()
    ww = KEYS_W / 52
    white_index = 0
    for midi in range(21, 109):
        if midi % 12 not in (1, 3, 6, 8, 10):
            x = -KEYS_W / 2 + ww * (white_index + 0.5)
            whites.add(
                *box_part((x - ww * 0.47, KEY_Y - WHITE_H, KEY_FRONT - WHITE_LEN), (x + ww * 0.47, KEY_Y, KEY_FRONT))
            )
            white_index += 1
        else:
            x = -KEYS_W / 2 + ww * white_index
            y = KEY_Y - WHITE_H / 2 + BLACK_H
            z0 = KEY_FRONT - WHITE_LEN
            blacks.add(
                *box_part((x - ww * 0.275, y - WHITE_H / 2, z0), (x + ww * 0.275, y + WHITE_H / 2, z0 + BLACK_LEN))
            )
    parts.add("white-keys", "white-key", whites, gear)
    parts.add("black-keys", "black-key", blacks, gear)

    # The PC on its long edge against the back; the amp and the interface lie in front of it.
    back = BACK + T
    items: list[Box] = []
    for name, label, mat, x0, w, h, d, gap in (
        ("pc", "PC", "pc", P.pcLeft, P.pcWidth, P.pcHeight, P.pcDepth, P.pcBackGap),
        ("amp", "Amp", "amp", P.ampLeft, P.ampWidth, P.ampHeight, P.ampDepth, P.ampBack),
        (
            "interface",
            "Interface",
            "interface",
            P.interfaceLeft,
            P.interfaceWidth,
            P.interfaceHeight,
            P.interfaceDepth,
            P.interfaceBack,
        ),
    ):
        it = Box(name, label, x0, x0 + w, back + gap, back + gap + d, SHELF_TOP, SHELF_TOP + h)
        parts.box(name, mat, (it.x0, it.y0, it.z0), (it.x1, it.y1, it.z1), gear)
        items.append(it)

    return dict(
        W2=W2,
        T=T,
        BACK=BACK,
        KEY_Y=KEY_Y,
        SHELF_TOP=SHELF_TOP,
        KB_BOTTOM=KB_BOTTOM,
        RIM_TOP=RIM_TOP,
        KEY_FRONT=KEY_FRONT,
        KEY_BACK=KEY_BACK,
        CASE_FRONT=CASE_FRONT,
        CHEEK_BACK=CHEEK_BACK,
        ARM_TOP=ARM_TOP,
        KS_TOP=KS_TOP,
        KS_BACK=KS_BACK,
        LIP_TOP=LIP_TOP,
        CTRL_FRONT=CTRL_FRONT,
        FB_Y=FB_Y,
        FB_Z=FB_Z,
        FL_Z=FL_Z,
        FB_LEN=FB_LEN,
        FB_TOP_OPEN=FB_TOP_OPEN,
        DESK_Y=DESK_Y,
        DESK_Z=DESK_Z,
        LID_FRONT=LID_FRONT,
        CTRL_W=CTRL_W,
        CTRL_TOP=CTRL_TOP,
        ctrlBackZ=ctrl_back_z,
        CHEEK=CHEEK,
        outer=outer,
        inner=inner,
        legs=legs,
        CASTER_H=CASTER_H,
        LEG_TOP_Y=LEG_TOP_Y,
        gearRects=spk + items,
        L=L,
        BOX_FRONT=BOX_FRONT,
        BOX_Y0=BOX_Y0,
        BOX_Y1=BOX_Y1,
        Z_BEND=Z_BEND,
        TAIL_R=TAIL_R,
        XR=XR,
        WALL_Z=BACK - P.wallGap,
    )


# ---------- Moving parts ----------


def pose(P: Params, view: Any) -> None:
    """Puts the moving parts where the view switches say."""

    def obj(name: str) -> bpy.types.Object:
        o = bpy.data.objects.get(name)
        if o is None:
            raise LookupError(f"No part named {name!r}: rebuild the model")
        return o

    if bpy.data.objects.get("fallboard hinge") is None:
        return  # not built yet
    fb_open = view.fallboard == "OPEN"
    set_rotation(obj("fallboard hinge"), rx=-math.pi / 2 if fb_open else 0)
    show(obj("fallboard-flap-closed"), not fb_open)
    show(obj("fallboard-flap-open"), fb_open)
    up = view.desk == "UP"
    set_rotation(obj("music-desk hinge"), rx=-P.deskSlant if up else -math.pi / 2)
    show(obj("music-desk-support"), up)
    set_rotation(obj("lid hinge"), rz=P.lidOpenAngle if view.lid == "OPEN" else 0)
    show(obj("lid-prop"), view.lid == "OPEN")
    for name, key in (("phone", "PHONE"), ("tablet", "TABLET"), ("sheet-music", "MUSIC")):
        show(obj(name), up and view.on_desk == key)


# ---------- Report: derived dimensions and design checks ----------


def measure(P: Params, m: dict[str, Any]) -> Report:
    """Derived values follow from the parameters. Checks turn the design rules into numbers: each
    gives a margin (positive = fine) and the minimum wanted, in cm."""

    def cm(v: float) -> float:
        return v * 100

    g = m["gearRects"]
    gaps: list[float] = []
    for i in range(len(g)):
        for j in range(i + 1, len(g)):
            a, b = g[i], g[j]
            gaps.append(max(max(a.x0, b.x0) - min(a.x1, b.x1), max(a.z0, b.z0) - min(a.z1, b.z1)))
    s = P.deskSlant
    tri = [(leg.x, leg.z) for leg in m["legs"]]
    footprint = m["outer"] + [(m["W2"], FRONT), (-m["W2"], FRONT)]
    tri_margin = inside_by(tri, centroid(footprint))
    lever_outer = P.pedalSpacing + pedal_half_width(P, P.pedalSetback)

    derived = [
        ["Overall height (to the top of the closed lid)", cm(m["RIM_TOP"] + P.lidThickness)],
        ["Footprint from the wall", cm(P.totalDepth + P.wallGap)],
        ["Knee room under the keybed", cm(m["KB_BOTTOM"])],
        ["Space between the arms", cm(2 * (m["W2"] - m["CHEEK"]))],
        ["Fallboard, open: top above the key tops", cm(m["FB_TOP_OPEN"] - m["KEY_Y"])],
        ["Music desk top above the floor (up)", cm(m["DESK_Y"] + P.deskHeight * math.cos(s))],
        ["Folded music desk: top above the floor", cm(m["DESK_Y"] + P.deskThickness + P.deskLipDepth)],
        ["Case depth behind the keyboard (inside)", cm(m["ctrlBackZ"] - (m["BACK"] + m["T"]))],
        ["Inside height (case bottom to lid)", cm(m["RIM_TOP"] - m["SHELF_TOP"])],
        ["Lid depth (front to back)", cm(m["LID_FRONT"] - (m["BACK"] - P.lidOverhang))],
        ["Width of the straight back", cm(m["XR"] - m["TAIL_R"] + m["W2"])],
        ["Bent side length (curved part)", cm(m["Z_BEND"] - (m["BACK"] + m["TAIL_R"]))],
        ["Leg length (caster to leg block)", cm(m["LEG_TOP_Y"] - m["CASTER_H"])],
    ]
    inner_full = case_outline(P, m["L"], m["T"], FRONT)
    checks = [
        ["Keyboard fits between the arms (each side)", cm(m["W2"] - m["CHEEK"] - m["CTRL_W"] / 2), 1],
        ["Keyboard clears the keyslip", cm(m["KS_BACK"] - m["CTRL_FRONT"]), 0],
        ["Keyslip hides the keyboard's front edge", cm(m["KS_TOP"] - m["LIP_TOP"]), 0.3],
        ["Fallboard clears the black keys", cm(m["FB_Y"] - (m["KEY_Y"] + P.blackKeyRise)), 0.5],
        ["Closed fallboard's flap clears the key fronts", cm(m["FL_Z"] - m["KEY_FRONT"]), 0.2],
        ["Keyboard back slides under the fallboard", cm(m["FB_Y"] - m["CTRL_TOP"]), 0.5],
        ["Open fallboard fits under the front board", cm(m["RIM_TOP"] - P.frontBoardHeight - m["FB_TOP_OPEN"]), 0.2],
        [
            "Music desk (up) stays over the strip, so the lid opens",
            cm(m["DESK_Z"] - P.deskHeight * math.sin(s) - m["LID_FRONT"]),
            0.5,
        ],
        ["Folded music desk stays on the lid", cm(m["DESK_Z"] - P.deskHeight - (m["BACK"] + m["T"])), 0],
        ["Tablet fits the music desk (height)", cm(P.deskHeight - P.deskLipHeight - P.tabletHeight), 0],
        [
            "Keyboard fits inside the rim",
            cm(
                rect_inside_by(
                    inner_full,
                    Box("keyboard", "Keyboard", -m["CTRL_W"] / 2, m["CTRL_W"] / 2, m["ctrlBackZ"], m["CHEEK_BACK"]),
                )
            ),
            0.5,
        ],
        ["Keyboard back clears the gear", cm(m["ctrlBackZ"] - max(it.z1 for it in g)), 1],
        ["Gear fits inside the rim", cm(min(rect_inside_by(m["inner"], it) for it in g)), 0.5],
        ["Gear doesn't overlap", cm(min(gaps)), 0.5],
        ["Gear fits under the lid", cm(min(m["RIM_TOP"] - it.y1 for it in g)), 1],
        ["The bent side has room to curve", cm(m["Z_BEND"] - (m["BACK"] + m["TAIL_R"])), 10],
        ["Stands steady: centre inside the three legs", cm(tri_margin), 10],
        [
            "Leg blocks sit under the case",
            cm(min(inside_by(footprint, (leg.x, leg.z)) - P.legBlockSize / 2 for leg in m["legs"])),
            0,
        ],
        ["Knee room under the keybed", cm(m["KB_BOTTOM"]), 60],
        [
            "Pedals come out of the pedal box",
            cm(
                min(
                    P.pedalHeight - SLOT_GAP - m["BOX_Y0"], m["BOX_Y1"] - (P.pedalHeight - SLOT_GAP + P.pedalSlotHeight)
                )
            ),
            0.5,
        ],
        ["Pedal slot fits the box", cm((P.lyreBoxWidth - P.pedalSlotWidth) / 2), 1],
        ["Pedal levers fit the slot (width)", cm(P.pedalSlotWidth / 2 - lever_outer), 0],
        ["Pedal levers fit the slot (height)", cm(P.pedalSlotHeight - SLOT_GAP - P.pedalThickness - P.pedalCrown), 0],
    ]
    return dict(derived=derived, checks=checks)
