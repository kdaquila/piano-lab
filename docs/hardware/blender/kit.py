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

import bmesh
import bpy
from mathutils import Vector, geometry

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTURES = os.path.normpath(os.path.join(HERE, '..', 'textures'))

# ---------- Coordinates ----------


def bv(p):
    """A point in model coordinates (x, y up, z towards the player) in Blender's."""
    x, y, z = p
    return (x, -z, y)


def set_rotation(obj, rx=0.0, ry=0.0, rz=0.0):
    """Turns an object about one of the model's axes (one at a time), as the three.js model did.

    The model's x, y and z axes are Blender's x, z and -y.
    """
    obj.rotation_euler = (rx, -rz, ry)


# ---------- Parameters ----------
# A schema entry: [folder, key, label, default, min, max, step, unit], as in the three.js models.
# Units: 'cm' is a length (stored in metres, shown in the scene's units), '°' an angle (stored
# in radians, shown in degrees) and '%' a percentage (stored as shown).


def to_stored(unit, v):
    if unit == 'cm':
        return v / 100
    if unit == '°':
        return math.radians(v)
    return v


def to_shown(unit, v):
    if unit == 'cm':
        return v * 100
    if unit == '°':
        return math.degrees(v)
    return v


def to_model(unit, v):
    """A stored value in model units: metres, radians, fractions."""
    return v / 100 if unit == '%' else v


class Params:
    """The parameters in model units, by name: P.width, P.deskSlant ..."""

    def __init__(self, values):
        self.__dict__.update(values)


def defaults(schema):
    return {key: to_stored(unit, d) for _, key, _, d, *_rest, unit in schema}


def read_params(model, scene):
    """The scene's parameters, in model units.

    Blender keeps float properties in single precision (0.005 comes back as 0.00499999988), so
    values are rounded as they're read, to 0.1 micrometre (or 0.1 microradian): far below anything
    that matters, and the checks then see the same numbers as the panel shows.
    """
    group = getattr(scene, prop_name(model))
    return Params({e[1]: round(to_model(e[7], getattr(group, e[1])), 7) for e in model.SCHEMA})


def prop_name(model):
    return f'piano_{model.NAME}'


def state_name(model):
    return f'piano_{model.NAME}_view'


# ---------- Building meshes ----------


class Mesh:
    """Vertices and faces collected from one or more parts, written out as one object."""

    def __init__(self):
        self.verts = []
        self.faces = []

    def add(self, verts, faces):
        base = len(self.verts)
        self.verts.extend(verts)
        self.faces.extend([[base + i for i in f] for f in faces])
        return self


class Group:
    """Where parts go: a collection, and optionally an empty they're parented to (a hinge).

    Parts are given in the group's own coordinates (model axes, metres).
    """

    def __init__(self, collection, empty=None):
        self.collection = collection
        self.empty = empty

    def sub(self, name, at=(0.0, 0.0, 0.0), rx=0.0, rz=0.0):
        """A child group: an empty at `at` (in this group's coordinates), its parts move with it."""
        e = bpy.data.objects.new(name, None)
        e.empty_display_type = 'PLAIN_AXES'
        e.empty_display_size = 0.05
        self.collection.objects.link(e)
        e.parent = self.empty
        e.location = bv(at)
        set_rotation(e, rx=rx, rz=rz)
        return Group(self.collection, e)

    def collection_group(self, name):
        """A child collection, for the Outliner: the case, the gear, the lyre ..."""
        c = bpy.data.collections.new(name)
        self.collection.children.link(c)
        return Group(c, self.empty)


SHARP_ANGLE = math.radians(30)


def emit(name, mesh, material, group, uv_tile=None, seed=0, uvs=None):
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
    me.from_pydata([p - centre for p in pts], [], mesh.faces)
    me.validate(clean_customdata=False)
    # Consistent outward normals, whatever order the faces were written in.
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.shade_smooth()
    me.set_sharp_from_angle(angle=SHARP_ANGLE)
    if uvs is not None or uv_tile:
        layer = me.uv_layers.new(name='UVMap')
        ou, ov = (seed * 0.6180339) % 1, (seed * 0.3710297) % 1
        for poly in me.polygons:
            n = poly.normal  # Blender axes: model x, -z, y
            ax, ay, az = abs(n.x), abs(n.z), abs(n.y)  # back in model axes
            for li in poly.loop_indices:
                vi = me.loops[li].vertex_index
                if uvs is not None:
                    layer.data[li].uv = uvs[vi]
                    continue
                x, y, z = mesh.verts[vi]
                if ay >= ax and ay >= az:
                    u, v = z, x  # top and bottom: grain left to right
                elif ax >= az:
                    u, v = z, y  # sides: grain vertical
                else:
                    u, v = x, y  # front and back: grain vertical
                layer.data[li].uv = (u / uv_tile + ou, v / uv_tile + ov)
    obj = bpy.data.objects.new(name, me)
    group.collection.objects.link(obj)
    obj.parent = group.empty
    obj.location = centre
    if material is not None:
        me.materials.append(material)
    return obj


# ---------- Shapes (all in model coordinates) ----------


def box_part(p0, p1):
    """A box between two corners."""
    (x0, y0, z0), (x1, y1, z1) = p0, p1
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
         (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    f = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [2, 3, 7, 6], [1, 2, 6, 5], [0, 4, 7, 3]]
    return v, f


def frustum_part(x, z, y0, y1, half0, half1):
    """A square post tapering from half-width half0 at y0 to half1 at y1 (a tapered leg)."""
    v = [(x - half0, y0, z - half0), (x + half0, y0, z - half0), (x + half0, y0, z + half0), (x - half0, y0, z + half0),
         (x - half1, y1, z - half1), (x + half1, y1, z - half1), (x + half1, y1, z + half1), (x - half1, y1, z + half1)]
    f = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]]
    return v, f


def ring_index(n, i):
    return i % n


def tube_part(ring_points, closed_ends=True):
    """A tube through a list of rings (each a list of points, all the same length), capped."""
    n = len(ring_points[0])
    v = [p for ring in ring_points for p in ring]
    f = []
    for r in range(len(ring_points) - 1):
        for i in range(n):
            a, b = r * n + i, r * n + (i + 1) % n
            f.append([a, b, b + n, a + n])
    if closed_ends:
        f.append(list(range(n))[::-1])
        last = (len(ring_points) - 1) * n
        f.append(list(range(last, last + n)))
    return v, f


def cylinder_part(a, b, r0, r1=None, seg=16):
    """A cylinder (or cone frustum) from point a to point b, radius r0 at a and r1 at b."""
    r1 = r0 if r1 is None else r1
    A, B = Vector(a), Vector(b)
    axis = (B - A).normalized()
    # Two directions across the axis.
    helper = Vector((1, 0, 0)) if abs(axis.x) < 0.9 else Vector((0, 1, 0))
    u = axis.cross(helper).normalized()
    w = axis.cross(u).normalized()
    rings = []
    for centre, r in ((A, r0), (B, r1)):
        rings.append([tuple(centre + r * (math.cos(2 * math.pi * k / seg) * u + math.sin(2 * math.pi * k / seg) * w))
                      for k in range(seg)])
    return tube_part(rings)


def lathe_x_part(profile, centre, seg=48):
    """A solid of revolution about an axis along x through `centre`: profile points are
    (radius, offset along x). Points on the axis (radius 0) become single vertices."""
    cx, cy, cz = centre
    v, f = [], []
    rows = []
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
    for r0, r1 in zip(rows, rows[1:]):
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


def dome_x_part(r, centre, direction, seg=20, rings=10):
    """A half sphere on a flat base, bulging along +x (direction 1) or -x (-1)."""
    profile = [(0.0, 0.0)]
    for k in range(rings + 1):
        t = math.pi / 2 * k / rings
        profile.append((r * math.cos(t), direction * r * math.sin(t)))
    profile[-1] = (0.0, direction * r)
    return lathe_x_part(profile, centre, seg)


def _fill(loops2d, lift):
    """Triangles filling a 2D outline (with holes): index triples into the loops' points."""
    tris = geometry.tessellate_polygon([[Vector((x, z, 0)) for x, z in loop] for loop in loops2d])
    return tris


def slab_part(outline, y0, y1, holes=()):
    """A flat part cut from a plan outline [(x, z), ...], with optional holes, from height y0 to y1."""
    loops = [list(outline)] + [list(h) for h in holes]
    v, f = [], []
    starts = []
    for loop in loops:
        starts.append(len(v))
        v.extend((x, y0, z) for x, z in loop)
    top = len(v)
    for loop in loops:
        v.extend((x, y1, z) for x, z in loop)
    if holes:
        for tri in _fill(loops, 0):
            f.append(list(tri))
            f.append([top + i for i in tri])
    else:
        n = len(outline)
        f.append(list(range(n)))
        f.append([top + i for i in range(n)])
    for s, loop in zip(starts, loops):
        n = len(loop)
        for i in range(n):
            a, b = s + i, s + (i + 1) % n
            f.append([a, b, top + b, top + a])
    return v, f


def extrude_x_part(profile, x0, x1):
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

    def __init__(self, x, y):
        self.pts = [(x, y)]

    def line_to(self, x, y):
        self.pts.append((x, y))
        return self

    def arc(self, cx, cy, r, start, end, clockwise=False, seg=24):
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

    def quad_to(self, qx, qy, x, y, seg=24):
        x0, y0 = self.pts[-1]
        for k in range(1, seg + 1):
            t = k / seg
            u = 1 - t
            self.pts.append((u * u * x0 + 2 * u * t * qx + t * t * x, u * u * y0 + 2 * u * t * qy + t * t * y))
        return self

    def points(self):
        pts = self.pts[:]
        if math.dist(pts[0], pts[-1]) < 1e-9:
            pts.pop()
        return pts


# ---------- Materials ----------
# Plain Principled BSDF materials, rebuilt on every build so the script stays their only source.

FINISHES = {
    # Satin American walnut veneer under a softer clear coat.
    'WALNUT': dict(grain='walnut_veneer_02', wood=0x7a675e, rough=0.8, coat=0.6, coat_rough=0.15,
                   dark=0x4e413b, fabric=(1.5, 0.98, 0.61)),
    # Pale silver oak under a matt clear coat, with a light grey-beige fabric.
    'OAK': dict(grain='silver_oak_veneer_01', wood=0xf2ece6, rough=0.85, coat=0.4, coat_rough=0.3,
                dark=0xb5aba2, fabric=(2.4, 2.2, 1.9)),
    # Polished ebony: no visible grain, a full mirror-like clear coat over a slightly soft black base.
    'BLACK': dict(grain=None, wood=0x0b0b0c, rough=0.35, coat=1.0, coat_rough=0.04,
                  dark=0x060606, fabric=(0.12, 0.12, 0.125)),
}


def srgb(hex_colour):
    """An sRGB hex colour as linear RGBA, as three.js's setHex does."""
    def lin(c):
        c /= 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return (lin((hex_colour >> 16) & 255), lin((hex_colour >> 8) & 255), lin(hex_colour & 255), 1.0)


def image(file, colour):
    path = os.path.join(TEXTURES, file)
    img = bpy.data.images.get(file)
    if img is None:
        img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
    return img


def material(name):
    """A material with an empty node tree and a Principled BSDF feeding the output."""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    out.location = (400, 0)
    bsdf = nt.nodes.new('ShaderNodeBsdfPrincipled')
    nt.links.new(bsdf.outputs['BSDF'], out.inputs['Surface'])
    return m, nt, bsdf


def textured(nt, bsdf, maps, size, rotate=False, tint=None, rough=None, normal_strength=1.0):
    """Wires image maps into a Principled BSDF: maps is {'color'|'rough'|'normal': file}.
    The UVs are in metres; `size` is the real size one tile of the image covers."""
    coord = nt.nodes.new('ShaderNodeTexCoord')
    mapping = nt.nodes.new('ShaderNodeMapping')
    mapping.inputs['Scale'].default_value = (1 / size, 1 / size, 1)
    if rotate:
        # Scans whose grain runs across the image turn a quarter turn: the UVs run grain along v.
        mapping.inputs['Rotation'].default_value = (0, 0, math.pi / 2)
    nt.links.new(coord.outputs['UV'], mapping.inputs['Vector'])

    def tex(file, colour):
        t = nt.nodes.new('ShaderNodeTexImage')
        t.image = image(file, colour)
        nt.links.new(mapping.outputs['Vector'], t.inputs['Vector'])
        return t

    if 'color' in maps:
        t = tex(maps['color'], True)
        if tint is not None:
            mix = nt.nodes.new('ShaderNodeMix')
            mix.data_type = 'RGBA'
            mix.blend_type = 'MULTIPLY'
            mix.inputs['Factor'].default_value = 1.0
            nt.links.new(t.outputs['Color'], mix.inputs['A'])
            mix.inputs['B'].default_value = tint
            nt.links.new(mix.outputs['Result'], bsdf.inputs['Base Color'])
        else:
            nt.links.new(t.outputs['Color'], bsdf.inputs['Base Color'])
    if 'rough' in maps:
        t = tex(maps['rough'], False)
        if rough is not None:
            # As three.js does: the roughness value scales the map.
            mul = nt.nodes.new('ShaderNodeMath')
            mul.operation = 'MULTIPLY'
            mul.inputs[1].default_value = rough
            nt.links.new(t.outputs['Color'], mul.inputs[0])
            nt.links.new(mul.outputs['Value'], bsdf.inputs['Roughness'])
        else:
            nt.links.new(t.outputs['Color'], bsdf.inputs['Roughness'])
    if 'normal' in maps:
        t = tex(maps['normal'], False)
        nm = nt.nodes.new('ShaderNodeNormalMap')
        nm.inputs['Strength'].default_value = normal_strength
        nt.links.new(t.outputs['Color'], nm.inputs['Color'])
        nt.links.new(nm.outputs['Normal'], bsdf.inputs['Normal'])


def plain(name, colour, rough, metal=0.0, coat=0.0, coat_rough=0.03, emit=None):
    m, nt, b = material(name)
    b.inputs['Base Color'].default_value = srgb(colour)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    b.inputs['Coat Weight'].default_value = coat
    b.inputs['Coat Roughness'].default_value = coat_rough
    if emit is not None:
        b.inputs['Emission Color'].default_value = srgb(emit)
        b.inputs['Emission Strength'].default_value = 1.0
    m.diffuse_color = srgb(colour)  # the Solid view's colour
    return m


def apply_finish(mats, finish):
    """Sets the wood, the dark inner wood and the speaker fabric for a finish."""
    f = FINISHES[finish]
    grain = f['grain']
    maps = ({'color': f'{grain}_diff_2k.jpg', 'rough': f'{grain}_rough_2k.jpg', 'normal': f'{grain}_nor_gl_2k.jpg'}
            if grain else {})
    for name, colour in (('wood', f['wood']), ('wood-dark', f['dark'])):
        m, nt, b = material(name)
        b.inputs['Roughness'].default_value = f['rough']
        b.inputs['Coat Weight'].default_value = f['coat'] if name == 'wood' else 0.0
        b.inputs['Coat Roughness'].default_value = f['coat_rough']
        if maps:
            textured(nt, b, maps, 1.0, rotate=True, tint=srgb(colour), rough=f['rough'])
        else:
            b.inputs['Base Color'].default_value = srgb(colour)
        m.diffuse_color = srgb(colour) if not maps else tuple(c * 1.6 for c in srgb(colour)[:3]) + (1.0,)
        mats[name] = m
    m, nt, b = material('fabric')
    textured(nt, b, {'color': 'fabric030_color_1k.jpg', 'rough': 'fabric030_rough_1k.jpg',
                     'normal': 'fabric030_normal_1k.jpg'}, 0.25, tint=f['fabric'] + (1.0,), rough=1.0)
    m.diffuse_color = tuple(min(1, c * 0.1) for c in f['fabric']) + (1.0,)
    mats['fabric'] = m


def make_materials(finish):
    mats = {}
    apply_finish(mats, finish)
    mats['white-key'] = plain('white-key', 0xf2efe6, 0.35, coat=1.0, coat_rough=0.06)
    mats['black-key'] = plain('black-key', 0x0d0d0e, 0.4, coat=1.0, coat_rough=0.08)
    # Polished, lacquered brass: fully metallic, lightly brushed, a thin clear coat.
    m, nt, b = material('brass')
    b.inputs['Base Color'].default_value = srgb(0xd8cd8a)
    b.inputs['Metallic'].default_value = 1.0
    b.inputs['Anisotropic'].default_value = 0.4
    b.inputs['Coat Weight'].default_value = 0.5
    b.inputs['Coat Roughness'].default_value = 0.05
    textured(nt, b, {'rough': 'metal009_rough_1k.jpg', 'normal': 'metal009_normal_1k.jpg'}, 0.25,
             rough=0.2, normal_strength=0.3)
    m.diffuse_color = srgb(0xd8cd8a)
    mats['brass'] = m
    # The same brass, polished smooth, for the casters' small round parts.
    mats['brass-smooth'] = plain('brass-smooth', 0xd8cd8a, 0.2, metal=1.0, coat=0.5, coat_rough=0.05)
    mats['rubber'] = plain('rubber', 0x222222, 0.8)
    mats['speaker'] = plain('speaker', 0x1c1c1e, 0.6)
    mats['cone'] = plain('cone', 0x2c2c2e, 0.9)
    mats['controller'] = plain('controller', 0x18181a, 0.5)
    mats['pc'] = plain('pc', 0x2a2a2d, 0.5)
    mats['amp'] = plain('amp', 0x9a9ca0, 0.35, metal=0.7)
    mats['interface'] = plain('interface', 0xb3121b, 0.4, metal=0.3)
    mats['device'] = plain('device', 0x111111, 0.3)
    mats['screen'] = plain('screen', 0x000000, 0.05, coat=1.0, coat_rough=0.02, emit=0x2a4a70)
    mats['paper'] = plain('paper', 0xf7f4ea, 0.9)
    mats['wall'] = plain('wall', 0xe4e1da, 1.0)
    m, nt, b = material('floor')
    textured(nt, b, {'color': 'laminate_floor_02_diff_1k.jpg', 'rough': 'laminate_floor_02_rough_1k.jpg',
                     'normal': 'laminate_floor_02_nor_gl_1k.jpg'}, 1.6, rough=1.0)
    m.diffuse_color = (0.35, 0.25, 0.17, 1)
    mats['floor'] = m
    return mats


# UV tile sizes (metres) by material: these get box-mapped UVs.
UV_TILE = {'wood': 1.0, 'wood-dark': 1.0, 'fabric': 0.25, 'brass': 0.25}


class Parts:
    """What a model's build uses to make parts: materials by name, and a running seed so
    neighbouring boards don't show the same patch of grain."""

    def __init__(self, mats):
        self.mats = mats
        self.seed = 0

    def add(self, name, mat, part_or_mesh, group, uvs=None):
        mesh = part_or_mesh if isinstance(part_or_mesh, Mesh) else Mesh().add(*part_or_mesh)
        self.seed += 1
        return emit(name, mesh, self.mats[mat] if mat else None, group, UV_TILE.get(mat), self.seed, uvs)

    def box(self, name, mat, p0, p1, group):
        return self.add(name, mat, box_part(p0, p1), group)

    def slab(self, name, mat, outline, y0, y1, group, holes=()):
        return self.add(name, mat, slab_part(outline, y0, y1, holes), group)

    def rod(self, name, mat, r, a, b, group, seg=16):
        return self.add(name, mat, cylinder_part(a, b, r, seg=seg), group)


# ---------- The room: floor, wall, light, world and cameras ----------

CAMERAS = {
    # name: (position, target, lens mm), in model coordinates
    'Three-quarter': ((1.7, 1.45, 2.3), (0, 0.6, 0), 40),
    'Player': ((0, 1.3, 1.0), (0, 0.92, -0.1), 24),
    'Front': ((0, 0.75, 3.6), (0, 0.65, 0), 40),
    'Side (treble)': ((3.2, 0.75, 0.05), (0, 0.6, 0.05), 40),
    'Top': ((0, 4.0, 0.001), (0, 0, 0), 40),
}


def look_at(obj, position, target):
    obj.location = bv(position)
    d = Vector(bv(target)) - Vector(bv(position))
    obj.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()


def build_room(collection, mats, wall_z):
    room = bpy.data.collections.new('Room')
    collection.children.link(room)
    g = Group(room)
    floor = emit('floor', Mesh().add([(-5, 0, -5), (5, 0, -5), (5, 0, 5), (-5, 0, 5)], [[0, 3, 2, 1]]),
                 mats['floor'], g, uvs=[(0, 0), (10 / 1.6, 0), (10 / 1.6, 10 / 1.6), (0, 10 / 1.6)])
    floor.data.set_sharp_from_angle(angle=0)
    wall = emit('wall', Mesh().add([(-3, 0, wall_z), (3, 0, wall_z), (3, 3, wall_z), (-3, 3, wall_z)], [[0, 1, 2, 3]]),
                mats['wall'], g)
    sun_data = bpy.data.lights.new('sun', 'SUN')
    sun_data.energy = 2.5
    sun_data.angle = math.radians(3)
    sun = bpy.data.objects.new('sun', sun_data)
    room.objects.link(sun)
    look_at(sun, (2, 4, 3), (0, 0, 0))
    for name, (pos, target, lens) in CAMERAS.items():
        cam_data = bpy.data.cameras.new(name)
        cam_data.lens = lens
        cam_data.clip_start = 0.05
        cam_data.clip_end = 50
        cam_data.display_size = 0.15  # small in the viewport: they're for looking through
        cam = bpy.data.objects.new(name, cam_data)
        room.objects.link(cam)
        # Hidden in the viewport (the default view starts where the three-quarter camera is);
        # looking through one and rendering from one still work.
        cam.hide_viewport = True
        look_at(cam, pos, target)
    return wall


def setup_world(scene):
    world = bpy.data.worlds.get('room') or bpy.data.worlds.new('room')
    scene.world = world
    nt = world.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputWorld')
    bg = nt.nodes.new('ShaderNodeBackground')
    env = nt.nodes.new('ShaderNodeTexEnvironment')
    env.image = image('lebombo_2k.exr', False)
    env.image.colorspace_settings.name = 'Linear Rec.709'
    bg.inputs['Strength'].default_value = 1.0
    nt.links.new(env.outputs['Color'], bg.inputs['Color'])
    nt.links.new(bg.outputs['Background'], out.inputs['Surface'])


def setup_scene(scene):
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.length_unit = 'CENTIMETERS'
    scene.unit_settings.scale_length = 1.0
    scene.unit_settings.system_rotation = 'DEGREES'
    setup_world(scene)


# ---------- Building and rebuilding ----------

ROOT = 'Piano'


def clear(scene):
    """Removes the piano and the room (everything under the Piano collection) and their data."""
    root = bpy.data.collections.get(ROOT)
    if root is None:
        return
    def walk(c):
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


def build(model, scene):
    """Builds the model from the scene's parameters, replacing what was there. Returns the report."""
    clear(scene)
    root = bpy.data.collections.get(ROOT)
    if root is None:
        root = bpy.data.collections.new(ROOT)
        scene.collection.children.link(root)
    view = getattr(scene, state_name(model))
    mats = make_materials(view.finish)
    P = read_params(model, scene)
    parts = Parts(mats)
    m = model.build(P, parts, Group(root))
    wall = build_room(root, mats, m['WALL_Z'])
    report = model.measure(P, m)
    scene['piano_report'] = json.dumps(report)
    # The parameters this build used: a saved file's parts match these, even if the panel's
    # values were changed afterwards without a rebuild.
    group = getattr(scene, prop_name(model))
    scene['piano_built_params'] = json.dumps({e[1]: getattr(group, e[1]) for e in model.SCHEMA})
    scene['piano_model'] = model.NAME
    apply_view(model, scene)
    if scene.camera is None:
        scene.camera = bpy.data.objects.get('Three-quarter')
    return report


def apply_view(model, scene):
    """Puts the moving parts where the view switches say, and shows or hides the wall."""
    view = getattr(scene, state_name(model))
    P = read_params(model, scene)
    model.pose(P, view)
    wall = bpy.data.objects.get('wall')
    if wall is not None:
        show(wall, view.show_wall)


def show(obj, visible):
    """Shows or hides an object and everything parented to it."""
    obj.hide_viewport = not visible
    obj.hide_render = not visible
    for child in obj.children:
        show(child, visible)


def report_text(report):
    lines = ['Derived:']
    for label, v in report['derived']:
        lines.append(f'  {label}: {v:.1f} cm')
    failing = [c for c in report['checks'] if c[1] < c[2] - 1e-9]
    lines.append('Checks: ' + (f'{len(failing)} failing' if failing else 'all pass'))
    for label, v, want in report['checks']:
        mark = 'ok ' if v >= want - 1e-9 else 'BAD'
        lines.append(f'  {mark} {label}: {v:.1f} cm (want >= {want} cm)')
    return '\n'.join(lines)


# ---------- The Piano tab ----------


def make_classes(model):
    """The property groups, operators and panels for one model."""
    schema = model.SCHEMA
    defaults_ = defaults(schema)

    def prop(entry):
        folder, key, label, d, lo, hi, step, unit = entry
        if unit == 'cm':
            return bpy.props.FloatProperty(name=label, default=defaults_[key], min=lo / 100, max=hi / 100,
                                           step=1, precision=1,
                                           subtype='DISTANCE', unit='LENGTH')
        if unit == '°':
            return bpy.props.FloatProperty(name=label, default=defaults_[key], min=math.radians(lo),
                                           max=math.radians(hi), step=1, precision=1,
                                           subtype='ANGLE', unit='ROTATION')
        return bpy.props.FloatProperty(name=label, default=d, min=lo, max=hi, step=100,
                                       precision=0, subtype='PERCENTAGE')

    params_cls = type(f'PIANO_PG_{model.NAME}', (bpy.types.PropertyGroup,),
                      {'__annotations__': {e[1]: prop(e) for e in schema}})

    def on_view_change(self, context):
        apply_view(model, context.scene)

    def on_finish_change(self, context):
        mats = {}
        apply_finish(mats, self.finish)

    view_props = {
        'finish': bpy.props.EnumProperty(name='Finish', items=[
            ('WALNUT', 'Walnut', ''), ('OAK', 'Silver oak', ''), ('BLACK', 'Black (polished ebony)', '')],
            default='WALNUT', update=on_finish_change),
        'show_wall': bpy.props.BoolProperty(name='Show wall', default=True, update=on_view_change),
    }
    for key, label, items, default in model.STATES:
        view_props[key] = bpy.props.EnumProperty(name=label, items=[(i, l, '') for i, l in items],
                                                 default=default, update=on_view_change)
    view_cls = type(f'PIANO_PG_{model.NAME}_view', (bpy.types.PropertyGroup,), {'__annotations__': view_props})

    class PIANO_OT_rebuild(bpy.types.Operator):
        """Rebuild the piano from the parameters (replaces any hand edits to its parts)"""
        bl_idname = 'piano.rebuild'
        bl_label = 'Rebuild'
        bl_options = {'REGISTER', 'UNDO'}

        def execute(self, context):
            build(model, context.scene)
            return {'FINISHED'}

    class PIANO_OT_reset(bpy.types.Operator):
        """Set every parameter back to its default (then Rebuild to see it)"""
        bl_idname = 'piano.reset_params'
        bl_label = 'Reset parameters'
        bl_options = {'REGISTER', 'UNDO'}

        def execute(self, context):
            group = getattr(context.scene, prop_name(model))
            for key, v in defaults_.items():
                setattr(group, key, v)
            return {'FINISHED'}

    class PIANO_OT_camera(bpy.types.Operator):
        """Look through one of the named cameras"""
        bl_idname = 'piano.camera'
        bl_label = 'Camera'
        name: bpy.props.StringProperty()

        def execute(self, context):
            cam = bpy.data.objects.get(self.name)
            if cam is None:
                return {'CANCELLED'}
            context.scene.camera = cam
            for area in context.screen.areas:
                if area.type == 'VIEW_3D':
                    area.spaces.active.region_3d.view_perspective = 'CAMERA'
            return {'FINISHED'}

    class Panel:
        bl_space_type = 'VIEW_3D'
        bl_region_type = 'UI'
        bl_category = 'Piano'

    class PIANO_PT_main(Panel, bpy.types.Panel):
        bl_label = model.TITLE
        bl_idname = 'PIANO_PT_main'

        def draw(self, context):
            col = self.layout.column(align=True)
            col.scale_y = 1.3
            col.operator('piano.rebuild', icon='FILE_REFRESH')
            self.layout.operator('piano.reset_params', icon='LOOP_BACK')

    class PIANO_PT_view(Panel, bpy.types.Panel):
        bl_label = 'View'
        bl_idname = 'PIANO_PT_view'
        bl_parent_id = 'PIANO_PT_main'

        def draw(self, context):
            view = getattr(context.scene, state_name(model))
            layout = self.layout
            layout.use_property_split = True
            layout.use_property_decorate = False
            for key, *_ in model.STATES:
                layout.prop(view, key)
            layout.prop(view, 'finish')
            layout.prop(view, 'show_wall')
            grid = layout.grid_flow(columns=2, align=True)
            for name in CAMERAS:
                grid.operator('piano.camera', text=name).name = name

    def report(context):
        raw = context.scene.get('piano_report')
        return json.loads(raw) if raw else None

    class PIANO_PT_checks(Panel, bpy.types.Panel):
        bl_label = ''
        bl_idname = 'PIANO_PT_checks'
        bl_parent_id = 'PIANO_PT_main'

        def draw_header(self, context):
            # The heading counts the failures, so they show with the panel folded.
            r = report(context)
            failing = sum(1 for _, v, want in r['checks'] if v < want - 1e-9) if r else 0
            row = self.layout.row()
            row.alert = failing > 0
            row.label(text='Checks (margin) · ' + (f'{failing} failing' if failing else 'all pass'))

        def draw(self, context):
            r = report(context)
            if not r:
                self.layout.label(text='Rebuild to measure')
                return
            col = self.layout.column(align=True)
            for label, v, want in r['checks']:
                ok = v >= want - 1e-9
                # The margin first, then the rule: a narrow sidebar cuts off the end of the rule.
                row = col.split(factor=0.3)
                row.alert = not ok
                row.label(text=f'{v:.1f} ≥ {want:g}', icon='CHECKMARK' if ok else 'ERROR')
                row.label(text=label)

    class PIANO_PT_derived(Panel, bpy.types.Panel):
        bl_label = 'Derived (no sliders)'
        bl_idname = 'PIANO_PT_derived'
        bl_parent_id = 'PIANO_PT_main'
        bl_options = {'DEFAULT_CLOSED'}

        def draw(self, context):
            r = report(context)
            if not r:
                return
            col = self.layout.column(align=True)
            for label, v in r['derived']:
                row = col.row()
                row.label(text=label)
                row.label(text=f'{v:.1f} cm')

    folder_panels = []
    folders = list(dict.fromkeys(e[0] for e in schema))
    for i, folder in enumerate(folders):
        keys = [e[1] for e in schema if e[0] == folder]

        def drawer(keys):
            def draw(self, context):
                group = getattr(context.scene, prop_name(model))
                layout = self.layout
                layout.use_property_split = True
                layout.use_property_decorate = False
                col = layout.column(align=True)
                for k in keys:
                    col.prop(group, k)
            return draw
        draw = drawer(keys)

        folder_panels.append(type(f'PIANO_PT_params_{i}', (Panel, bpy.types.Panel), {
            'bl_label': folder, 'bl_idname': f'PIANO_PT_params_{i}', 'bl_parent_id': 'PIANO_PT_main',
            'bl_options': {'DEFAULT_CLOSED'}, 'draw': draw}))

    return [params_cls, view_cls, PIANO_OT_rebuild, PIANO_OT_reset, PIANO_OT_camera,
            PIANO_PT_main, PIANO_PT_view, PIANO_PT_checks, PIANO_PT_derived, *folder_panels]


def register(model):
    classes = make_classes(model)
    for c in classes:
        bpy.utils.register_class(c)
    setattr(bpy.types.Scene, prop_name(model), bpy.props.PointerProperty(type=classes[0]))
    setattr(bpy.types.Scene, state_name(model), bpy.props.PointerProperty(type=classes[1]))
