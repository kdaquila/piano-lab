"""What Blender runs (through `npm run blender`, see scripts/blender/open.ts):

    blender [file.blend] --python main.py -- <model> [options]

With no options, the Blender window opens with the model built (or, given a .blend file, as it
was saved, without rebuilding it) and the Piano tab in the sidebar (N). Headless options:

    --report                 print the derived dimensions and the checks
    --render out.png         render a still: --view <camera>, --engine eevee|cycles,
                             --samples N, --size WxH
    --inspect                (with a .blend file) list how it differs from what the script builds
    --set key=value          a parameter, in its panel units (cm, degrees, %); repeatable
    --state key=value        a view switch, e.g. lid=open, fallboard=closed; repeatable
    --save out.blend         save the built scene
"""

import importlib
import json
import math
import os
import sys
from dataclasses import dataclass, field
from typing import Any, cast

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit


@dataclass
class Options:
    model: str
    sets: list[str] = field(default_factory=list)
    states: list[str] = field(default_factory=list)
    report: bool = False
    render: str | None = None
    inspect: bool = False
    save: str | None = None
    view: str = "Three-quarter"
    engine: str = "eevee"
    samples: int | None = None
    size: str = "1600x1000"


def parse(argv: list[str]) -> Options:
    """The options after `--` on Blender's command line."""
    args = argv[argv.index("--") + 1 :] if "--" in argv else []
    if not args:
        raise SystemExit("Name the model: grand or upright")
    opts = Options(model=args[0])
    rest = iter(args[1:])

    def value(option: str) -> str:
        v = next(rest, None)
        if v is None:
            raise SystemExit(f"{option} needs a value")
        return v

    for a in rest:
        if a == "--report":
            opts.report = True
        elif a == "--inspect":
            opts.inspect = True
        elif a == "--render":
            opts.render = value(a)
        elif a == "--save":
            opts.save = value(a)
        elif a == "--view":
            opts.view = value(a)
        elif a == "--engine":
            opts.engine = value(a)
        elif a == "--samples":
            opts.samples = int(value(a))
        elif a == "--size":
            opts.size = value(a)
        elif a == "--set":
            opts.sets.append(value(a))
        elif a == "--state":
            opts.states.append(value(a))
        else:
            raise SystemExit(f"Unknown option: {a}")
    return opts


def apply_sets(model: kit.Model, scene: bpy.types.Scene, sets: list[str]) -> None:
    """Sets parameters given as key=value, in their panel units."""
    group = getattr(scene, kit.prop_name(model))
    units = {e[1]: e[7] for e in model.SCHEMA}
    for s in sets:
        key, _, v = s.partition("=")
        if key not in units:
            raise SystemExit(f"No parameter {key!r}")
        setattr(group, key, kit.to_stored(units[key], float(v)))


def apply_states(model: kit.Model, scene: bpy.types.Scene, states: list[str]) -> None:
    """Sets view switches given as key=value (wall=hide, lid=open ...)."""
    view = getattr(scene, kit.state_name(model))
    for s in states:
        key, _, v = s.partition("=")
        if key == "wall":
            view.show_wall = v.lower() in ("1", "true", "yes", "show", "on")
        else:
            setattr(view, key, v.upper())


def clear_default_scene() -> None:
    """The startup file's cube, light and camera aren't part of the piano."""
    for name in ("Cube", "Light", "Camera"):
        o = bpy.data.objects.get(name)
        if o is not None and o.parent is None:
            bpy.data.objects.remove(o)


def find_camera(name: str) -> bpy.types.Object:
    """A named camera, by the start of its name (case doesn't matter)."""
    for o in bpy.data.objects:
        if o.type == "CAMERA" and o.name.lower().startswith(name.lower()):
            return o
    raise SystemExit(f"No camera {name!r}: " + ", ".join(kit.CAMERAS))


def render(scene: bpy.types.Scene, opts: Options) -> None:
    """Renders a still from a named camera to a PNG."""
    assert opts.render is not None
    w, _, h = opts.size.partition("x")
    scene.render.resolution_x, scene.render.resolution_y = int(w), int(h)
    scene.render.resolution_percentage = 100
    scene.camera = find_camera(opts.view)
    if opts.engine == "cycles":
        # The engine enum lists what's registered at runtime; the stubs only know EEVEE.
        cast(Any, scene.render).engine = "CYCLES"
        cycles = cast(Any, scene).cycles  # Cycles' settings come from its add-on, not in the stubs
        cycles.samples = opts.samples or 128
        cycles.use_denoising = True
        try:
            prefs = cast(Any, bpy.context.preferences).addons["cycles"].preferences
            prefs.compute_device_type = "OPTIX"
            prefs.get_devices()
            for d in prefs.devices:
                d.use = True
            cycles.device = "GPU"
        except Exception:  # no supported GPU: render on the CPU
            cycles.device = "CPU"
    elif opts.engine == "workbench":
        cast(Any, scene.render).engine = "BLENDER_WORKBENCH"
    else:
        scene.render.engine = "BLENDER_EEVEE"
        eevee = scene.eevee
        assert eevee is not None
        eevee.taa_render_samples = opts.samples or 64
    scene.render.filepath = os.path.abspath(opts.render)
    scene.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)
    print(f"Rendered {scene.render.filepath}")


def cm(v: Vector) -> str:
    """A position or offset in Blender's axes, in cm."""
    return f"({v.x * 100:.1f}, {v.y * 100:.1f}, {v.z * 100:.1f}) cm"


def world(o: bpy.types.Object) -> Matrix:
    """An object's transform in the world, from its own transform and its parents'. (Its
    matrix_world isn't kept up to date while it's hidden, as the cameras are.)"""
    m = o.matrix_basis.copy()
    while o.parent is not None:
        m = o.matrix_parent_inverse @ m
        o = o.parent
        m = o.matrix_basis @ m
    return m


def mesh_of(o: bpy.types.Object) -> bpy.types.Mesh | None:
    return o.data if isinstance(o.data, bpy.types.Mesh) else None


def compare(a: bpy.types.Object, b: bpy.types.Object) -> list[str]:
    """How an edited part (a) differs from the freshly built one (b), in words."""
    notes = []
    if a.hide_viewport != b.hide_viewport:
        notes.append("shown" if not a.hide_viewport else "hidden")
    la, lb = world(a).translation, world(b).translation
    if (la - lb).length > 1e-4:
        notes.append(f"origin moved by {cm(la - lb)}")
    ra, rb = world(a).to_euler(), world(b).to_euler()
    turned = [ra[i] - rb[i] for i in range(3)]
    if any(abs(t) > 1e-4 for t in turned):
        notes.append("turned by (" + ", ".join(f"{math.degrees(t):.1f}" for t in turned) + ") degrees")
    sa, sb = world(a).to_scale(), world(b).to_scale()
    scaled = [sa[i] / sb[i] for i in range(3)]
    if any(abs(s - 1) > 1e-4 for s in scaled):
        notes.append("scaled by (" + ", ".join(f"{s:.3f}" for s in scaled) + ")")
    ma, mb = mesh_of(a), mesh_of(b)
    if ma is not None and mb is not None:
        if len(ma.vertices) != len(mb.vertices) or len(ma.polygons) != len(mb.polygons):
            notes.append(
                f"reshaped: {len(mb.vertices)} -> {len(ma.vertices)} vertices, "
                f"{len(mb.polygons)} -> {len(ma.polygons)} faces"
            )
        elif not notes:
            wa, wb = world(a), world(b)
            moved = [(wa @ va.co) - (wb @ vb.co) for va, vb in zip(ma.vertices, mb.vertices, strict=True)]
            big = [d for d in moved if d.length > 1e-4]
            if big:
                worst = max(big, key=lambda d: d.length)
                notes.append(f"reshaped: {len(big)} vertices moved, the most by {cm(worst)}")
        if [m.name if m else None for m in ma.materials] != [m.name if m else None for m in mb.materials]:
            notes.append(f"material {[m.name if m else None for m in ma.materials]}")
    return notes


def inspect(model: kit.Model, scene: bpy.types.Scene) -> None:
    """Lists how the open .blend differs from what the script builds: the parameters changed from
    their defaults, then each part moved, turned, resized, reshaped, added or deleted by hand
    (compared with a build from the parameters the file's parts were last built with)."""
    entries = {e[1]: e for e in model.SCHEMA}
    group = getattr(scene, kit.prop_name(model))
    defaults = kit.defaults(model.SCHEMA)
    raw = scene.get("piano_built_params")
    built: dict[str, float] = json.loads(raw) if isinstance(raw, str) else {}
    print("Parameters changed from their defaults:")
    changed = False
    for key, d in defaults.items():
        v = getattr(group, key)
        b = built.get(key, v)
        if abs(v - d) > 1e-6 or abs(b - v) > 1e-6:
            unit = entries[key][7]
            note = (
                "" if abs(b - v) <= 1e-6 else f" (not rebuilt: the parts were built with {kit.to_shown(unit, b):.2f})"
            )
            print(
                f"  {key} ({entries[key][0]}: {entries[key][2]}): {kit.to_shown(unit, d):g} -> "
                f"{kit.to_shown(unit, v):.2f} {unit}{note}"
            )
            changed = True
    if not changed:
        print("  none")
    current = {key: getattr(group, key) for key in defaults}
    for key, b in built.items():
        if key in defaults:
            setattr(group, key, b)

    # Set the edited objects aside under other names, build afresh from the same parameters, and
    # compare object by object (in world space, in cm).
    root = bpy.data.collections.get(kit.ROOT)
    edited: dict[str, bpy.types.Object] = {}
    if root is not None:
        for o in root.all_objects:
            edited[o.name] = o
        for name, o in edited.items():
            o.name = f"edited:{name}"
        root.name = "edited:Piano"
    kit.build(model, scene)
    fresh = {o.name: o for o in bpy.data.collections[kit.ROOT].all_objects}
    view_layer = bpy.context.view_layer
    if view_layer is not None:
        view_layer.update()
    for key, v in current.items():
        setattr(group, key, v)

    print("\nParts (Blender axes: x to the treble, y away from the player, z up):")
    any_diff = False
    for name in sorted(set(edited) | set(fresh)):
        a, b2 = edited.get(name), fresh.get(name)
        if a is None:
            print(f"  {name}: deleted")
            any_diff = True
            continue
        if b2 is None:
            print(f"  {name}: added ({a.type.lower()}) at {cm(world(a).translation)}")
            ma = mesh_of(a)
            if ma is not None:
                wa = world(a)
                pts = [wa @ v.co for v in ma.vertices]
                lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
                hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
                print(f"      spans {cm(lo)} to {cm(hi)}, {len(pts)} vertices")
            any_diff = True
            continue
        notes = compare(a, b2)
        if notes:
            any_diff = True
            print(f"  {name}: " + "; ".join(notes))
    if not any_diff:
        print("  no differences")


def show_piano_tab(view: bool) -> None:
    """Opens the sidebar on the Piano tab and, with `view`, points the 3D viewport the way the
    three-quarter camera looks (without looking through it)."""
    cam = bpy.data.objects["Three-quarter"]
    found = False
    wm = bpy.context.window_manager
    assert wm is not None
    for window in wm.windows:
        for area in window.screen.areas:
            space = area.spaces.active
            if not isinstance(space, bpy.types.SpaceView3D):
                continue
            space.show_region_ui = True
            r3d = space.region_3d
            if view and r3d is not None:
                space.clip_start = 0.01
                space.clip_end = 100
                r3d.view_perspective = "PERSP"
                target = Vector(kit.bv((0, 0.6, 0)))
                r3d.view_location = target
                r3d.view_rotation = cam.rotation_euler.to_quaternion()
                r3d.view_distance = (cam.location - target).length
            for region in area.regions:
                if region.type == "UI":
                    # The tabs are the panels' categories, known only at runtime.
                    cast(Any, region).active_panel_category = "Piano"
                    found = found or cast(Any, region).active_panel_category == "Piano"
            area.tag_redraw()
    if not found:
        raise RuntimeError("The sidebar has no Piano tab yet")


def main() -> None:
    opts = parse(sys.argv)
    model = cast(kit.Model, importlib.import_module(opts.model))
    kit.register(model)
    scene = bpy.context.scene
    assert scene is not None
    opened = bool(bpy.data.filepath)
    if not opened:
        clear_default_scene()
    kit.setup_scene(scene)
    apply_sets(model, scene, opts.sets)
    apply_states(model, scene, opts.states)
    if opts.inspect:
        if not opened:
            raise SystemExit("--inspect needs a .blend file")
        inspect(model, scene)
        return
    report: kit.Report | None
    if not opened or opts.sets:
        report = kit.build(model, scene)
    else:
        kit.apply_view(model, scene)
        report = kit.stored_report(scene)
    if opts.report:
        print(kit.report_text(report) if report else "No report: the file was saved before any build")
    if opts.render:
        render(scene, opts)
    if opts.save:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(opts.save))
    if not bpy.app.background:
        # The window and its sidebar are ready a moment after the script runs: until then,
        # try again.
        tries = [0]

        def later() -> float | None:
            tries[0] += 1
            try:
                show_piano_tab(view=not opened)
            # Until the sidebar has drawn once, its tab is read-only (AttributeError) or the
            # Piano tab isn't there yet (RuntimeError); the camera may not exist yet (KeyError).
            except (AttributeError, RuntimeError, KeyError):
                return 0.5 if tries[0] < 20 else None
            return None

        bpy.app.timers.register(later, first_interval=0.5)


main()
