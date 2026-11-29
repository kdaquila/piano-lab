"""The toolbox the cabinet models share: parameters, the Piano tab, geometry, materials, the room.

Each model (grand.py, upright.py) is a module with its parameters (SCHEMA), its moving parts
(STATES, pose) and its build and checks (build, measure). This file turns those into a Blender
scene, and main.py runs it, either in the Blender window or headless.

Deliberately plain Blender: every part is a mesh whose vertices are written out here, parented
to empties where it hinges. No modifiers, Geometry Nodes, constraints or drivers, so the script
alone says exactly what each object is.

The models are written in the three.js models' coordinates, which they were ported from:
x = width (bass on the left), y = up, z = towards the player, in metres. `bv` turns those into
Blender's (x, -z, y): Blender's z is up, and the player stands on its -y side, so Blender's
Front view (numpad 1) looks at the keys.
"""

import json
import math
import os
from collections.abc import Callable, Iterable, Sequence
from itertools import pairwise
from typing import Any, Literal, Protocol, TypedDict, cast

import bmesh
import bpy
from mathutils import Vector, geometry

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.normpath(os.path.join(HERE, "..", "textures"))

# Points in model coordinates, plan points (x, z) and profile points (two coordinates).
Vec3 = tuple[float, float, float]
Vec2 = tuple[float, float]
Faces = list[list[int]]
# A part's vertices and faces, before it's written out as an object.
Part = tuple[list[Vec3], Faces]
Colour = tuple[float, float, float, float]
# What an operator's execute() returns, as Blender declares it.
OperatorResult = set[Literal["RUNNING_MODAL", "CANCELLED", "FINISHED", "PASS_THROUGH", "INTERFACE"]]

# A schema entry: [folder, key, label, default, min, max, step, unit], as in the three.js models.
SchemaEntry = list[Any]
# A view switch: [key, label, [(value, label), ...], default].
StateEntry = list[Any]


class Report(TypedDict):
    """The derived dimensions [label, cm] and the checks [label, margin cm, minimum cm]."""

    derived: list[list[Any]]
    checks: list[list[Any]]


class Params:
    """The parameters in model units (metres, radians, fractions), by name: P.width, P.deskSlant ..."""

    def __init__(self, values: dict[str, float]) -> None:
        self._values = values

    def __getattr__(self, name: str) -> float:
        try:
            return self.__dict__["_values"][name]  # type: ignore[no-any-return]
        except KeyError:
            raise AttributeError(name) from None


class Model(Protocol):
    """What a model module (grand.py) provides."""

    NAME: str
    TITLE: str
    SCHEMA: list[SchemaEntry]
    STATES: list[StateEntry]

    def build(self, P: Params, parts: "Parts", root: "Group") -> dict[str, Any]: ...

    def measure(self, P: Params, m: dict[str, Any]) -> Report: ...

    def pose(self, P: Params, view: Any) -> None: ...


# ---------- Coordinates ----------


def bv(p: Sequence[float]) -> Vec3:
    """A point in model coordinates (x, y up, z towards the player) in Blender's."""
    x, y, z = p
    return (x, -z, y)


def set_rotation(obj: bpy.types.Object, rx: float = 0.0, ry: float = 0.0, rz: float = 0.0) -> None:
    """Turns an object about one of the model's axes (one at a time), as the three.js model did.

    The model's x, y and z axes are Blender's x, z and -y.
    """
    obj.rotation_euler = (rx, -rz, ry)


# ---------- Parameters ----------
# Units: 'cm' is a length (stored in metres, shown in the scene's units), '°' an angle (stored
# in radians, shown in degrees) and '%' a percentage (stored as shown).


def to_stored(unit: str, v: float) -> float:
    """A value as the panel shows it (cm, degrees, %), as Blender stores it."""
    if unit == "cm":
        return v / 100
    if unit == "°":
        return math.radians(v)
    return v


def to_shown(unit: str, v: float) -> float:
    """A stored value as the panel shows it (cm, degrees, %)."""
    if unit == "cm":
        return v * 100
    if unit == "°":
        return math.degrees(v)
    return v


def to_model(unit: str, v: float) -> float:
    """A stored value in model units: metres, radians, fractions."""
    return v / 100 if unit == "%" else v


def defaults(schema: list[SchemaEntry]) -> dict[str, float]:
    """Each parameter's default, as Blender stores it."""
    return {e[1]: to_stored(e[7], e[3]) for e in schema}


def prop_name(model: Model) -> str:
    """The Scene property holding the model's parameters."""
    return f"piano_{model.NAME}"


def state_name(model: Model) -> str:
    """The Scene property holding the model's view switches."""
    return f"piano_{model.NAME}_view"


def read_params(model: Model, scene: bpy.types.Scene) -> Params:
    """The scene's parameters, in model units.

    Blender keeps float properties in single precision (0.005 comes back as 0.00499999988), so
    values are rounded as they're read, to 0.1 micrometre (or 0.1 microradian): far below anything
    that matters, and the checks then see the same numbers as the panel shows.
    """
    group = getattr(scene, prop_name(model))
    return Params({e[1]: round(to_model(e[7], getattr(group, e[1])), 7) for e in model.SCHEMA})


# ---------- Building meshes ----------


class Mesh:
    """Vertices and faces collected from one or more parts, written out as one object."""

    def __init__(self) -> None:
        self.verts: list[Vec3] = []
        self.faces: Faces = []

    def add(self, verts: Sequence[Vec3], faces: Iterable[Sequence[int]]) -> "Mesh":
        """Adds a part's vertices and faces; returns this mesh."""
        base = len(self.verts)
        self.verts.extend(verts)
        self.faces.extend([[base + i for i in f] for f in faces])
        return self


class Group:
    """Where parts go: a collection, and optionally an empty they're parented to (a hinge).

    Parts are given in the group's own coordinates (model axes, metres).
    """

    def __init__(self, collection: bpy.types.Collection, empty: bpy.types.Object | None = None) -> None:
        self.collection = collection
        self.empty = empty

    def sub(self, name: str, at: Vec3 = (0.0, 0.0, 0.0), rx: float = 0.0, rz: float = 0.0) -> "Group":
        """A child group: an empty at `at` (in this group's coordinates), its parts move with it."""
        e = bpy.data.objects.new(name, None)
        e.empty_display_type = "PLAIN_AXES"
        e.empty_display_size = 0.05
        self.collection.objects.link(e)
        e.parent = self.empty
        e.location = bv(at)
        set_rotation(e, rx=rx, rz=rz)
        return Group(self.collection, e)

    def collection_group(self, name: str) -> "Group":
        """A child collection, for the Outliner: the case, the gear, the lyre ..."""
        c = bpy.data.collections.new(name)
        self.collection.children.link(c)
        return Group(c, self.empty)


SHARP_ANGLE = math.radians(30)


def emit(
    name: str,
    mesh: Mesh,
    material: bpy.types.Material | None,
    group: Group,
    uv_tile: float | None = None,
    seed: int = 0,
    uvs: Sequence[Vec2] | None = None,
) -> bpy.types.Object:
    """Writes out a mesh as an object, with its origin at the middle of its bounding box.

    Faces meeting at more than 30 degrees get a sharp edge; the rest shade smooth (curved sides).
    UVs: `uvs` gives one per vertex (a part that maps its own); otherwise, with `uv_tile` (the
    texture's size in metres), each face is projected along its main axis, as in the three.js
    models' box mapping: the grain runs up the sides and front and across the top.
    """
    pts = [Vector(bv(v)) for v in mesh.verts]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    centre = (lo + hi) / 2
    me = bpy.data.meshes.new(name)
    me.from_pydata([(p.x - centre.x, p.y - centre.y, p.z - centre.z) for p in pts], [], mesh.faces)
    me.validate(clean_customdata=False)
    # Consistent outward normals, whatever order the faces were written in.
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(me)
    bm.free()
    me.shade_smooth()
    me.set_sharp_from_angle(angle=SHARP_ANGLE)
    if uvs is not None or uv_tile:
        layer = me.uv_layers.new(name="UVMap")
        assert layer is not None
        ou, ov = (seed * 0.6180339) % 1, (seed * 0.3710297) % 1
        for poly in me.polygons:
            n = poly.normal  # Blender axes: model x, -z, y
            ax, ay, az = abs(n.x), abs(n.z), abs(n.y)  # back in model axes
            for li in poly.loop_indices:
                vi = me.loops[li].vertex_index
                if uvs is not None:
                    layer.data[li].uv = uvs[vi]
                    continue
                tile = uv_tile or 1.0
                x, y, z = mesh.verts[vi]
                if ay >= ax and ay >= az:
                    u, v = z, x  # top and bottom: grain left to right
                elif ax >= az:
                    u, v = z, y  # sides: grain vertical
                else:
                    u, v = x, y  # front and back: grain vertical
                layer.data[li].uv = (u / tile + ou, v / tile + ov)
    obj = bpy.data.objects.new(name, me)
    group.collection.objects.link(obj)
    obj.parent = group.empty
    obj.location = centre
    if material is not None:
        me.materials.append(material)
    return obj


# ---------- Shapes (all in model coordinates) ----------


def box_part(p0: Vec3, p1: Vec3) -> Part:
    """A box between two corners."""
    (x0, y0, z0), (x1, y1, z1) = p0, p1
    v = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]  # fmt: skip
    f = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [2, 3, 7, 6], [1, 2, 6, 5], [0, 4, 7, 3]]
    return v, f


def frustum_part(x: float, z: float, y0: float, y1: float, half0: float, half1: float) -> Part:
    """A square post tapering from half-width half0 at y0 to half1 at y1 (a tapered leg)."""
    v = [
        (x - half0, y0, z - half0), (x + half0, y0, z - half0), (x + half0, y0, z + half0), (x - half0, y0, z + half0),
        (x - half1, y1, z - half1), (x + half1, y1, z - half1), (x + half1, y1, z + half1), (x - half1, y1, z + half1),
    ]  # fmt: skip
    f = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]]
    return v, f


def tube_part(ring_points: Sequence[Sequence[Vec3]], closed_ends: bool = True) -> Part:
    """A tube through a list of rings (each a list of points, all the same length), capped."""
    n = len(ring_points[0])
    v = [p for ring in ring_points for p in ring]
    f: Faces = []
    for r in range(len(ring_points) - 1):
        for i in range(n):
            a, b = r * n + i, r * n + (i + 1) % n
            f.append([a, b, b + n, a + n])
    if closed_ends:
        f.append(list(range(n))[::-1])
        last = (len(ring_points) - 1) * n
        f.append(list(range(last, last + n)))
    return v, f


def cylinder_part(a: Vec3, b: Vec3, r0: float, r1: float | None = None, seg: int = 16) -> Part:
    """A cylinder (or cone frustum) from point a to point b, radius r0 at a and r1 at b."""
    r_end = r0 if r1 is None else r1
    A, B = Vector(a), Vector(b)
    axis = Vector((b[0] - a[0], b[1] - a[1], b[2] - a[2])).normalized()
    # Two directions across the axis.
    helper = Vector((1, 0, 0)) if abs(axis.x) < 0.9 else Vector((0, 1, 0))
    # (The stubs type cross() as a number or a vector: for 3D vectors it's a vector.)
    u = cast(Vector, axis.cross(helper)).normalized()
    w = cast(Vector, axis.cross(u)).normalized()
    rings: list[list[Vec3]] = []
    for centre, r in ((A, r0), (B, r_end)):
        ring: list[Vec3] = []
        for k in range(seg):
            p = centre + r * (math.cos(2 * math.pi * k / seg) * u + math.sin(2 * math.pi * k / seg) * w)
            ring.append((p.x, p.y, p.z))
        rings.append(ring)
    return tube_part(rings)


def lathe_x_part(profile: Sequence[Vec2], centre: Vec3, seg: int = 48) -> Part:
    """A solid of revolution about an axis along x through `centre`: profile points are
    (radius, offset along x). Points on the axis (radius 0) become single vertices."""
    cx, cy, cz = centre
    v: list[Vec3] = []
    f: Faces = []
    rows: list[list[int]] = []
    for r, a in profile:
        if r < 1e-9:
            v.append((cx + a, cy, cz))
            rows.append([len(v) - 1])
        else:
            start = len(v)
            for k in range(seg):
                t = 2 * math.pi * k / seg
                v.append((cx + a, cy + r * math.cos(t), cz + r * math.sin(t)))
            rows.append(list(range(start, start + seg)))
    for r0, r1 in pairwise(rows):
        for k in range(seg):
            if len(r0) == 1 and len(r1) == 1:
                continue
            if len(r0) == 1:
                f.append([r0[0], r1[k], r1[(k + 1) % seg]])
            elif len(r1) == 1:
                f.append([r0[k], r1[0], r0[(k + 1) % seg]])
            else:
                f.append([r0[k], r1[k], r1[(k + 1) % seg], r0[(k + 1) % seg]])
    return v, f


def dome_x_part(r: float, centre: Vec3, direction: int, seg: int = 20, rings: int = 10) -> Part:
    """A half sphere on a flat base, bulging along +x (direction 1) or -x (-1)."""
    profile: list[Vec2] = [(0.0, 0.0)]
    for k in range(rings + 1):
        t = math.pi / 2 * k / rings
        profile.append((r * math.cos(t), direction * r * math.sin(t)))
    profile[-1] = (0.0, direction * r)
    return lathe_x_part(profile, centre, seg)


def slab_part(outline: Sequence[Vec2], y0: float, y1: float, holes: Sequence[Sequence[Vec2]] = ()) -> Part:
    """A flat part cut from a plan outline [(x, z), ...], with optional holes, from height y0 to y1."""
    loops = [list(outline)] + [list(h) for h in holes]
    v: list[Vec3] = []
    f: Faces = []
    starts = []
    for loop in loops:
        starts.append(len(v))
        v.extend((x, y0, z) for x, z in loop)
    top = len(v)
    for loop in loops:
        v.extend((x, y1, z) for x, z in loop)
    if holes:
        # A face can't have holes: fill the outline and its holes with triangles.
        polylines = [[(x, z, 0.0) for x, z in loop] for loop in loops]
        for tri in geometry.tessellate_polygon(polylines):
            f.append(list(tri))
            f.append([top + i for i in tri])
    else:
        n = len(outline)
        f.append(list(range(n)))
        f.append([top + i for i in range(n)])
    for s, loop in zip(starts, loops, strict=True):
        n = len(loop)
        for i in range(n):
            a, b = s + i, s + (i + 1) % n
            f.append([a, b, top + b, top + a])
    return v, f


def extrude_x_part(profile: Sequence[Vec2], x0: float, x1: float) -> Part:
    """A profile drawn in side view [(z, y), ...], extruded across from x0 to x1 (the arms)."""
    n = len(profile)
    v = [(x0, y, z) for z, y in profile] + [(x1, y, z) for z, y in profile]
    f = [list(range(n)), list(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        f.append([i, j, n + j, n + i])
    return v, f


class Path2D:
    """A 2D outline drawn like a three.js Shape: lines, arcs and quadratic curves."""

    def __init__(self, x: float, y: float) -> None:
        self.pts: list[Vec2] = [(x, y)]

    def line_to(self, x: float, y: float) -> "Path2D":
        """A straight line to (x, y)."""
        self.pts.append((x, y))
        return self

    def arc(
        self, cx: float, cy: float, r: float, start: float, end: float, clockwise: bool = False, seg: int = 24
    ) -> "Path2D":
        """An arc about (cx, cy) from angle `start` to `end`, turning clockwise (decreasing
        angle) or anticlockwise, as three.js's absarc. Starts with a line to its first point."""
        if clockwise and end > start:
            end -= 2 * math.pi
        if not clockwise and end < start:
            end += 2 * math.pi
        for k in range(seg + 1):
            t = start + (end - start) * k / seg
            p = (cx + r * math.cos(t), cy + r * math.sin(t))
            if math.dist(p, self.pts[-1]) > 1e-9:
                self.pts.append(p)
        return self

    def quad_to(self, qx: float, qy: float, x: float, y: float, seg: int = 24) -> "Path2D":
        """A quadratic curve to (x, y), pulled towards (qx, qy)."""
        x0, y0 = self.pts[-1]
        for k in range(1, seg + 1):
            t = k / seg
            u = 1 - t
            self.pts.append((u * u * x0 + 2 * u * t * qx + t * t * x, u * u * y0 + 2 * u * t * qy + t * t * y))
        return self

    def points(self) -> list[Vec2]:
        """The outline's points, without repeating the first at the end."""
        pts = self.pts[:]
        if math.dist(pts[0], pts[-1]) < 1e-9:
            pts.pop()
        return pts


# ---------- Materials ----------
# Plain Principled BSDF materials, rebuilt on every build so the script stays their only source.


class Finish(TypedDict):
    grain: str | None
    wood: int
    rough: float
    coat: float
    coat_rough: float
    dark: int
    fabric: tuple[float, float, float]


FINISHES: dict[str, Finish] = {
    # Satin American walnut veneer under a softer clear coat.
    'WALNUT': Finish(
        grain='walnut_veneer_02', wood=0x7A675E, rough=0.8, coat=0.6, coat_rough=0.15, dark=0x4E413B,
        fabric=(1.5, 0.98, 0.61),
    ),
    # Pale silver oak under a matt clear coat, with a light grey-beige fabric.
    'OAK': Finish(
        grain='silver_oak_veneer_01', wood=0xF2ECE6, rough=0.85, coat=0.4, coat_rough=0.3, dark=0xB5ABA2,
        fabric=(2.4, 2.2, 1.9),
    ),
    # Polished ebony: no visible grain, a full mirror-like clear coat over a slightly soft black base.
    'BLACK': Finish(
        grain=None, wood=0x0B0B0C, rough=0.35, coat=1.0, coat_rough=0.04, dark=0x060606, fabric=(0.12, 0.12, 0.125)
    ),
}  # fmt: skip


def srgb(hex_colour: int) -> Colour:
    """An sRGB hex colour as linear RGBA, as three.js's setHex does."""

    def lin(c: float) -> float:
        c /= 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    return (lin((hex_colour >> 16) & 255), lin((hex_colour >> 8) & 255), lin(hex_colour & 255), 1.0)


def image(file: str, colour: bool) -> bpy.types.Image:
    """One of the textures, loaded once."""
    img = bpy.data.images.get(file)
    if img is None:
        img = bpy.data.images.load(os.path.join(TEXTURES, file), check_existing=True)
    settings = img.colorspace_settings
    assert settings is not None
    # A colour space enum Blender fills at runtime, which the stubs can't list.
    cast(Any, settings).name = "sRGB" if colour else "Non-Color"
    return img


def material(name: str) -> tuple[bpy.types.Material, bpy.types.ShaderNodeTree, bpy.types.Node]:
    """A material with an empty node tree and a Principled BSDF feeding the output."""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    nt = m.node_tree
    assert nt is not None
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (400, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return m, nt, bsdf


def set_viewport_colour(m: bpy.types.Material, colour: Colour) -> None:
    """The colour the Solid view shows the material in."""
    # The stubs type it as the array Blender stores, which a tuple sets.
    m.diffuse_color = colour  # type: ignore[assignment]


def set_input(node: bpy.types.Node, name: str | int, value: Any) -> None:
    """Sets a node input's value (its socket type decides what the value is)."""
    node.inputs[name].default_value = value  # type: ignore[attr-defined]


def textured(
    nt: bpy.types.ShaderNodeTree,
    bsdf: bpy.types.Node,
    maps: dict[str, str],
    size: float,
    rotate: bool = False,
    tint: Colour | None = None,
    rough: float | None = None,
    normal_strength: float = 1.0,
) -> None:
    """Wires image maps into a Principled BSDF: maps is {'color'|'rough'|'normal': file}.
    The UVs are in metres; `size` is the real size one tile of the image covers."""
    coord = nt.nodes.new("ShaderNodeTexCoord")
    mapping = nt.nodes.new("ShaderNodeMapping")
    set_input(mapping, "Scale", (1 / size, 1 / size, 1))
    if rotate:
        # Scans whose grain runs across the image turn a quarter turn: the UVs run grain along v.
        set_input(mapping, "Rotation", (0, 0, math.pi / 2))
    nt.links.new(coord.outputs["UV"], mapping.inputs["Vector"])

    def tex(file: str, colour: bool) -> bpy.types.Node:
        t = nt.nodes.new("ShaderNodeTexImage")
        cast(Any, t).image = image(file, colour)
        nt.links.new(mapping.outputs["Vector"], t.inputs["Vector"])
        return t

    if "color" in maps:
        t = tex(maps["color"], True)
        if tint is not None:
            mix = nt.nodes.new("ShaderNodeMix")
            cast(Any, mix).data_type = "RGBA"
            cast(Any, mix).blend_type = "MULTIPLY"
            set_input(mix, "Factor", 1.0)
            nt.links.new(t.outputs["Color"], mix.inputs["A"])
            set_input(mix, "B", tint)
            nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
        else:
            nt.links.new(t.outputs["Color"], bsdf.inputs["Base Color"])
    if "rough" in maps:
        t = tex(maps["rough"], False)
        if rough is not None:
            # As three.js does: the roughness value scales the map.
            mul = nt.nodes.new("ShaderNodeMath")
            cast(Any, mul).operation = "MULTIPLY"
            set_input(mul, 1, rough)
            nt.links.new(t.outputs["Color"], mul.inputs[0])
            nt.links.new(mul.outputs["Value"], bsdf.inputs["Roughness"])
        else:
            nt.links.new(t.outputs["Color"], bsdf.inputs["Roughness"])
    if "normal" in maps:
        t = tex(maps["normal"], False)
        nm = nt.nodes.new("ShaderNodeNormalMap")
        set_input(nm, "Strength", normal_strength)
        nt.links.new(t.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])


def plain(
    name: str,
    colour: int,
    rough: float,
    metal: float = 0.0,
    coat: float = 0.0,
    coat_rough: float = 0.03,
    emission: int | None = None,
) -> bpy.types.Material:
    """A material of one colour, with no textures."""
    m, _, b = material(name)
    set_input(b, "Base Color", srgb(colour))
    set_input(b, "Roughness", rough)
    set_input(b, "Metallic", metal)
    set_input(b, "Coat Weight", coat)
    set_input(b, "Coat Roughness", coat_rough)
    if emission is not None:
        set_input(b, "Emission Color", srgb(emission))
        set_input(b, "Emission Strength", 1.0)
    set_viewport_colour(m, srgb(colour))
    return m


def apply_finish(mats: dict[str, bpy.types.Material], finish: str) -> None:
    """Sets the wood, the dark inner wood and the speaker fabric for a finish."""
    f = FINISHES[finish]
    grain = f["grain"]
    maps = (
        {"color": f"{grain}_diff_2k.jpg", "rough": f"{grain}_rough_2k.jpg", "normal": f"{grain}_nor_gl_2k.jpg"}
        if grain
        else {}
    )
    for name, colour in (("wood", f["wood"]), ("wood-dark", f["dark"])):
        m, nt, b = material(name)
        set_input(b, "Roughness", f["rough"])
        set_input(b, "Coat Weight", f["coat"] if name == "wood" else 0.0)
        set_input(b, "Coat Roughness", f["coat_rough"])
        if maps:
            textured(nt, b, maps, 1.0, rotate=True, tint=srgb(colour), rough=f["rough"])
        else:
            set_input(b, "Base Color", srgb(colour))
        r, g, bl, _ = srgb(colour)
        set_viewport_colour(m, (r * 1.6, g * 1.6, bl * 1.6, 1.0) if maps else (r, g, bl, 1.0))
        mats[name] = m
    m, nt, b = material("fabric")
    fr, fg, fb = f["fabric"]
    textured(
        nt, b,
        {'color': 'fabric030_color_1k.jpg', 'rough': 'fabric030_rough_1k.jpg', 'normal': 'fabric030_normal_1k.jpg'},
        0.25, tint=(fr, fg, fb, 1.0), rough=1.0,
    )  # fmt: skip
    set_viewport_colour(m, (min(1, fr * 0.1), min(1, fg * 0.1), min(1, fb * 0.1), 1.0))
    mats["fabric"] = m


def make_materials(finish: str) -> dict[str, bpy.types.Material]:
    """Every material the models use, by name."""
    mats: dict[str, bpy.types.Material] = {}
    apply_finish(mats, finish)
    mats["white-key"] = plain("white-key", 0xF2EFE6, 0.35, coat=1.0, coat_rough=0.06)
    mats["black-key"] = plain("black-key", 0x0D0D0E, 0.4, coat=1.0, coat_rough=0.08)
    # Polished, lacquered brass: fully metallic, lightly brushed, a thin clear coat.
    m, nt, b = material("brass")
    set_input(b, "Base Color", srgb(0xD8CD8A))
    set_input(b, "Metallic", 1.0)
    set_input(b, "Anisotropic", 0.4)
    set_input(b, "Coat Weight", 0.5)
    set_input(b, "Coat Roughness", 0.05)
    textured(
        nt, b, {'rough': 'metal009_rough_1k.jpg', 'normal': 'metal009_normal_1k.jpg'}, 0.25, rough=0.2,
        normal_strength=0.3,
    )  # fmt: skip
    set_viewport_colour(m, srgb(0xD8CD8A))
    mats["brass"] = m
    # The same brass, polished smooth, for the casters' small round parts.
    mats["brass-smooth"] = plain("brass-smooth", 0xD8CD8A, 0.2, metal=1.0, coat=0.5, coat_rough=0.05)
    mats["rubber"] = plain("rubber", 0x222222, 0.8)
    mats["speaker"] = plain("speaker", 0x1C1C1E, 0.6)
    mats["cone"] = plain("cone", 0x2C2C2E, 0.9)
    mats["controller"] = plain("controller", 0x18181A, 0.5)
    mats["pc"] = plain("pc", 0x2A2A2D, 0.5)
    mats["amp"] = plain("amp", 0x9A9CA0, 0.35, metal=0.7)
    mats["interface"] = plain("interface", 0xB3121B, 0.4, metal=0.3)
    mats["device"] = plain("device", 0x111111, 0.3)
    mats["screen"] = plain("screen", 0x000000, 0.05, coat=1.0, coat_rough=0.02, emission=0x2A4A70)
    mats["paper"] = plain("paper", 0xF7F4EA, 0.9)
    mats["wall"] = plain("wall", 0xE4E1DA, 1.0)
    m, nt, b = material("floor")
    textured(
        nt, b,
        {'color': 'laminate_floor_02_diff_1k.jpg', 'rough': 'laminate_floor_02_rough_1k.jpg',
         'normal': 'laminate_floor_02_nor_gl_1k.jpg'},
        1.6, rough=1.0,
    )  # fmt: skip
    set_viewport_colour(m, (0.35, 0.25, 0.17, 1))
    mats["floor"] = m
    return mats


# UV tile sizes (metres) by material: these get box-mapped UVs.
UV_TILE = {"wood": 1.0, "wood-dark": 1.0, "fabric": 0.25, "brass": 0.25}


class Parts:
    """What a model's build uses to make parts: materials by name, and a running seed so
    neighbouring boards don't show the same patch of grain."""

    def __init__(self, mats: dict[str, bpy.types.Material]) -> None:
        self.mats = mats
        self.seed = 0

    def add(
        self, name: str, mat: str, part: Part | Mesh, group: Group, uvs: Sequence[Vec2] | None = None
    ) -> bpy.types.Object:
        """A part (or a mesh of several) as one object."""
        mesh = part if isinstance(part, Mesh) else Mesh().add(*part)
        self.seed += 1
        return emit(name, mesh, self.mats[mat], group, UV_TILE.get(mat), self.seed, uvs)

    def box(self, name: str, mat: str, p0: Vec3, p1: Vec3, group: Group) -> bpy.types.Object:
        """A box between two corners."""
        return self.add(name, mat, box_part(p0, p1), group)

    def slab(
        self,
        name: str,
        mat: str,
        outline: Sequence[Vec2],
        y0: float,
        y1: float,
        group: Group,
        holes: Sequence[Sequence[Vec2]] = (),
    ) -> bpy.types.Object:
        """A flat part cut from a plan outline."""
        return self.add(name, mat, slab_part(outline, y0, y1, holes), group)

    def rod(self, name: str, mat: str, r: float, a: Vec3, b: Vec3, group: Group, seg: int = 16) -> bpy.types.Object:
        """A round rod from point a to point b."""
        return self.add(name, mat, cylinder_part(a, b, r, seg=seg), group)


# ---------- The room: floor, wall, light, world and cameras ----------

CAMERAS: dict[str, tuple[Vec3, Vec3, float]] = {
    # name: (position, target, lens mm), in model coordinates
    "Three-quarter": ((1.7, 1.45, 2.3), (0, 0.6, 0), 40),
    "Player": ((0, 1.3, 1.0), (0, 0.92, -0.1), 24),
    "Front": ((0, 0.75, 3.6), (0, 0.65, 0), 40),
    "Side (treble)": ((3.2, 0.75, 0.05), (0, 0.6, 0.05), 40),
    "Top": ((0, 4.0, 0.001), (0, 0, 0), 40),
}


def look_at(obj: bpy.types.Object, position: Vec3, target: Vec3) -> None:
    """Places an object (a camera or light) at `position`, facing `target`."""
    obj.location = bv(position)
    d = Vector(bv(target)) - Vector(bv(position))
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def build_room(collection: bpy.types.Collection, mats: dict[str, bpy.types.Material], wall_z: float) -> None:
    """The floor, the wall behind the piano, the sun and the named cameras."""
    room = bpy.data.collections.new("Room")
    collection.children.link(room)
    g = Group(room)
    floor_uv = 10 / 1.6  # one floor texture tile covers 1.6 m
    floor = emit(
        'floor', Mesh().add([(-5, 0, -5), (5, 0, -5), (5, 0, 5), (-5, 0, 5)], [[0, 3, 2, 1]]), mats['floor'], g,
        uvs=[(0, 0), (floor_uv, 0), (floor_uv, floor_uv), (0, floor_uv)],
    )  # fmt: skip
    assert isinstance(floor.data, bpy.types.Mesh)
    floor.data.set_sharp_from_angle(angle=0)
    emit(
        'wall', Mesh().add([(-3, 0, wall_z), (3, 0, wall_z), (3, 3, wall_z), (-3, 3, wall_z)], [[0, 1, 2, 3]]),
        mats['wall'], g,
    )  # fmt: skip
    sun_data = bpy.data.lights.new("sun", "SUN")
    assert isinstance(sun_data, bpy.types.SunLight)
    sun_data.energy = 2.5
    sun_data.angle = math.radians(3)
    sun = bpy.data.objects.new("sun", sun_data)
    room.objects.link(sun)
    look_at(sun, (2, 4, 3), (0, 0, 0))
    for name, (pos, target, lens) in CAMERAS.items():
        cam_data = bpy.data.cameras.new(name)
        cam_data.lens = lens
        cam_data.clip_start = 0.05
        cam_data.clip_end = 50
        cam_data.display_size = 0.15
        cam = bpy.data.objects.new(name, cam_data)
        room.objects.link(cam)
        # Hidden in the viewport (the default view starts where the three-quarter camera is);
        # looking through one and rendering from one still work.
        cam.hide_viewport = True
        look_at(cam, pos, target)


def setup_world(scene: bpy.types.Scene) -> None:
    """The room's light and reflections: the HDRI photo of a living room."""
    world = bpy.data.worlds.get("room") or bpy.data.worlds.new("room")
    scene.world = world
    nt = world.node_tree
    assert nt is not None
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    hdri = image("lebombo_2k.exr", False)
    settings = hdri.colorspace_settings
    assert settings is not None
    cast(Any, settings).name = "Linear Rec.709"  # filled at runtime, as above
    cast(Any, env).image = hdri
    set_input(bg, "Strength", 1.0)
    nt.links.new(env.outputs["Color"], bg.inputs["Color"])
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])


def setup_scene(scene: bpy.types.Scene) -> None:
    """Centimetres and degrees in the UI, and the room's light."""
    scene.unit_settings.system = "METRIC"
    # Its choices depend on the unit system, so the stubs can't list them.
    cast(Any, scene.unit_settings).length_unit = "CENTIMETERS"
    scene.unit_settings.scale_length = 1.0
    scene.unit_settings.system_rotation = "DEGREES"
    setup_world(scene)


# ---------- Building and rebuilding ----------

ROOT = "Piano"


def clear() -> None:
    """Removes the piano and the room (everything under the Piano collection) and their data."""
    root = bpy.data.collections.get(ROOT)
    if root is None:
        return

    def walk(c: bpy.types.Collection) -> None:
        for child in list(c.children):
            walk(child)
            bpy.data.collections.remove(child)
        for o in list(c.objects):
            data = o.data
            bpy.data.objects.remove(o)
            if data is not None and data.users == 0:
                if isinstance(data, bpy.types.Mesh):
                    bpy.data.meshes.remove(data)
                elif isinstance(data, bpy.types.Camera):
                    bpy.data.cameras.remove(data)
                elif isinstance(data, bpy.types.Light):
                    bpy.data.lights.remove(data)

    walk(root)


def build(model: Model, scene: bpy.types.Scene) -> Report:
    """Builds the model from the scene's parameters, replacing what was there. Returns the report."""
    clear()
    root = bpy.data.collections.get(ROOT)
    if root is None:
        root = bpy.data.collections.new(ROOT)
        scene.collection.children.link(root)
    view = getattr(scene, state_name(model))
    mats = make_materials(view.finish)
    P = read_params(model, scene)
    m = model.build(P, Parts(mats), Group(root))
    build_room(root, mats, m["WALL_Z"])
    report = model.measure(P, m)
    scene["piano_report"] = json.dumps(report)
    # The parameters this build used: a saved file's parts match these, even if the panel's
    # values were changed afterwards without a rebuild.
    group = getattr(scene, prop_name(model))
    scene["piano_built_params"] = json.dumps({e[1]: getattr(group, e[1]) for e in model.SCHEMA})
    scene["piano_model"] = model.NAME
    apply_view(model, scene)
    if scene.camera is None:
        scene.camera = bpy.data.objects.get("Three-quarter")
    return report


def apply_view(model: Model, scene: bpy.types.Scene) -> None:
    """Puts the moving parts where the view switches say, and shows or hides the wall."""
    view = getattr(scene, state_name(model))
    model.pose(read_params(model, scene), view)
    wall = bpy.data.objects.get("wall")
    if wall is not None:
        show(wall, view.show_wall)


def show(obj: bpy.types.Object | None, visible: bool) -> None:
    """Shows or hides an object and everything parented to it."""
    if obj is None:
        return
    obj.hide_viewport = not visible
    obj.hide_render = not visible
    for child in obj.children:
        show(child, visible)


def stored_report(scene: bpy.types.Scene) -> Report | None:
    """The report of the scene's last build, if there was one."""
    raw = scene.get("piano_report")
    return json.loads(raw) if isinstance(raw, str) else None


def report_text(report: Report) -> str:
    """The report as text, for the terminal."""
    lines = ["Derived:"]
    for label, v in report["derived"]:
        lines.append(f"  {label}: {v:.1f} cm")
    failing = [c for c in report["checks"] if c[1] < c[2] - 1e-9]
    lines.append("Checks: " + (f"{len(failing)} failing" if failing else "all pass"))
    for label, v, want in report["checks"]:
        mark = "ok " if v >= want - 1e-9 else "BAD"
        lines.append(f"  {mark} {label}: {v:.1f} cm (want >= {want} cm)")
    return "\n".join(lines)


# ---------- The Piano tab ----------


def scene_of(context: bpy.types.Context) -> bpy.types.Scene:
    """The context's scene (always there for the Piano tab's panels and operators)."""
    scene = context.scene
    assert scene is not None
    return scene


def layout_of(panel: bpy.types.Panel) -> bpy.types.UILayout:
    """A panel's layout (always there while it draws)."""
    layout = panel.layout
    assert layout is not None
    return layout


def make_classes(model: Model) -> list[type]:
    """The property groups, operators and panels for one model."""
    schema = model.SCHEMA
    stored_defaults = defaults(schema)

    def prop(entry: SchemaEntry) -> Any:
        _, key, label, d, lo, hi, _, unit = entry
        if unit == "cm":
            return bpy.props.FloatProperty(
                name=label, default=stored_defaults[key], min=lo / 100, max=hi / 100, step=1, precision=1,
                subtype='DISTANCE', unit='LENGTH',
            )  # fmt: skip
        if unit == "°":
            return bpy.props.FloatProperty(
                name=label, default=stored_defaults[key], min=math.radians(lo), max=math.radians(hi), step=1,
                precision=1, subtype='ANGLE', unit='ROTATION',
            )  # fmt: skip
        return bpy.props.FloatProperty(
            name=label, default=d, min=lo, max=hi, step=100, precision=0, subtype="PERCENTAGE"
        )

    params_cls = type(
        f"PIANO_PG_{model.NAME}", (bpy.types.PropertyGroup,), {"__annotations__": {e[1]: prop(e) for e in schema}}
    )

    def on_view_change(self: Any, context: bpy.types.Context) -> None:
        apply_view(model, scene_of(context))

    def on_finish_change(self: Any, context: bpy.types.Context) -> None:
        apply_finish({}, self.finish)

    view_props: dict[str, Any] = {
        "finish": bpy.props.EnumProperty(
            name="Finish",
            items=[("WALNUT", "Walnut", ""), ("OAK", "Silver oak", ""), ("BLACK", "Black (polished ebony)", "")],
            default="WALNUT",
            update=on_finish_change,
        ),
        "show_wall": bpy.props.BoolProperty(name="Show wall", default=True, update=on_view_change),
    }
    for key, label, items, default in model.STATES:
        view_props[key] = bpy.props.EnumProperty(
            name=label, items=[(value, text, "") for value, text in items], default=default, update=on_view_change
        )
    view_cls = type(f"PIANO_PG_{model.NAME}_view", (bpy.types.PropertyGroup,), {"__annotations__": view_props})

    class PIANO_OT_rebuild(bpy.types.Operator):
        """Rebuild the piano from the parameters (replaces any hand edits to its parts)"""

        bl_idname = "piano.rebuild"
        bl_label = "Rebuild"
        bl_options = {"REGISTER", "UNDO"}

        def execute(self, context: bpy.types.Context) -> OperatorResult:
            build(model, scene_of(context))
            return {"FINISHED"}

    class PIANO_OT_reset(bpy.types.Operator):
        """Set every parameter back to its default (then Rebuild to see it)"""

        bl_idname = "piano.reset_params"
        bl_label = "Reset parameters"
        bl_options = {"REGISTER", "UNDO"}

        def execute(self, context: bpy.types.Context) -> OperatorResult:
            group = getattr(scene_of(context), prop_name(model))
            for key, v in stored_defaults.items():
                setattr(group, key, v)
            return {"FINISHED"}

    def camera_execute(self: Any, context: bpy.types.Context) -> OperatorResult:
        cam = bpy.data.objects.get(self.name)
        if cam is None:
            return {"CANCELLED"}
        scene_of(context).camera = cam
        screen = context.screen
        for area in screen.areas if screen else []:
            space = area.spaces.active
            if isinstance(space, bpy.types.SpaceView3D) and space.region_3d is not None:
                space.region_3d.view_perspective = "CAMERA"
        return {"FINISHED"}

    # Built with type(), like the property groups: Blender reads properties from __annotations__.
    camera_cls = type(
        "PIANO_OT_camera",
        (bpy.types.Operator,),
        {
            "__doc__": "Look through one of the named cameras",
            "__annotations__": {"name": bpy.props.StringProperty()},
            "bl_idname": "piano.camera",
            "bl_label": "Camera",
            "execute": camera_execute,
        },
    )

    class PianoPanel(bpy.types.Panel):
        # A base for the tab's panels (not registered itself): the sidebar's Piano tab.
        bl_space_type = "VIEW_3D"
        bl_region_type = "UI"
        bl_category = "Piano"

    class PIANO_PT_main(PianoPanel):
        bl_label = model.TITLE
        bl_idname = "PIANO_PT_main"

        def draw(self, context: bpy.types.Context) -> None:
            col = layout_of(self).column(align=True)
            col.scale_y = 1.3
            col.operator("piano.rebuild", icon="FILE_REFRESH")
            layout_of(self).operator("piano.reset_params", icon="LOOP_BACK")

    class PIANO_PT_view(PianoPanel):
        bl_label = "View"
        bl_idname = "PIANO_PT_view"
        bl_parent_id = "PIANO_PT_main"

        def draw(self, context: bpy.types.Context) -> None:
            view = getattr(scene_of(context), state_name(model))
            layout = layout_of(self)
            layout.use_property_split = True
            layout.use_property_decorate = False
            for entry in model.STATES:
                layout.prop(view, entry[0])
            layout.prop(view, "finish")
            layout.prop(view, "show_wall")
            grid = layout.grid_flow(columns=2, align=True)
            for name in CAMERAS:
                op = grid.operator("piano.camera", text=name)
                cast(Any, op).name = name  # the operator's own property

    class PIANO_PT_checks(PianoPanel):
        bl_label = ""
        bl_idname = "PIANO_PT_checks"
        bl_parent_id = "PIANO_PT_main"

        def draw_header(self, context: bpy.types.Context) -> None:
            # The heading counts the failures, so they show with the panel folded.
            r = stored_report(scene_of(context))
            failing = sum(1 for _, v, want in r["checks"] if v < want - 1e-9) if r else 0
            row = layout_of(self).row()
            row.alert = failing > 0
            row.label(text="Checks (margin) · " + (f"{failing} failing" if failing else "all pass"))

        def draw(self, context: bpy.types.Context) -> None:
            r = stored_report(scene_of(context))
            if not r:
                layout_of(self).label(text="Rebuild to measure")
                return
            col = layout_of(self).column(align=True)
            for label, v, want in r["checks"]:
                ok = v >= want - 1e-9
                # The margin first, then the rule: a narrow sidebar cuts off the end of the rule.
                row = col.split(factor=0.3)
                row.alert = not ok
                row.label(text=f"{v:.1f} ≥ {want:g}", icon="CHECKMARK" if ok else "ERROR")
                row.label(text=label)

    class PIANO_PT_derived(PianoPanel):
        bl_label = "Derived (no sliders)"
        bl_idname = "PIANO_PT_derived"
        bl_parent_id = "PIANO_PT_main"
        bl_options = {"DEFAULT_CLOSED"}

        def draw(self, context: bpy.types.Context) -> None:
            r = stored_report(scene_of(context))
            if not r:
                return
            col = layout_of(self).column(align=True)
            for label, v in r["derived"]:
                row = col.row()
                row.label(text=label)
                row.label(text=f"{v:.1f} cm")

    def folder_drawer(keys: list[str]) -> Callable[[Any, bpy.types.Context], None]:
        def draw(self: Any, context: bpy.types.Context) -> None:
            group = getattr(scene_of(context), prop_name(model))
            layout = layout_of(self)
            layout.use_property_split = True
            layout.use_property_decorate = False
            col = layout.column(align=True)
            for k in keys:
                col.prop(group, k)

        return draw

    folder_panels: list[type] = []
    folders = list(dict.fromkeys(e[0] for e in schema))
    for i, folder in enumerate(folders):
        folder_panels.append(
            type(
                f"PIANO_PT_params_{i}",
                (PianoPanel,),
                {
                    "bl_label": folder,
                    "bl_idname": f"PIANO_PT_params_{i}",
                    "bl_parent_id": "PIANO_PT_main",
                    "bl_options": {"DEFAULT_CLOSED"},
                    "draw": folder_drawer([e[1] for e in schema if e[0] == folder]),
                },
            )
        )

    return [
        params_cls, view_cls, PIANO_OT_rebuild, PIANO_OT_reset, camera_cls,
        PIANO_PT_main, PIANO_PT_view, PIANO_PT_checks, PIANO_PT_derived, *folder_panels,
    ]  # fmt: skip


def register(model: Model) -> None:
    """Registers the model's Piano tab and its Scene properties."""
    classes = make_classes(model)
    for c in classes:
        bpy.utils.register_class(c)
    setattr(bpy.types.Scene, prop_name(model), bpy.props.PointerProperty(type=classes[0]))
    setattr(bpy.types.Scene, state_name(model), bpy.props.PointerProperty(type=classes[1]))
