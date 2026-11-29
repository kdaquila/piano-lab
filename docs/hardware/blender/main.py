"""What Blender runs (through `npm run blender`, see scripts/blender.ts):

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
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402


def parse(argv):
    args = argv[argv.index('--') + 1:] if '--' in argv else []
    if not args:
        raise SystemExit('Name the model: grand or upright')
    opts = dict(model=args[0], sets=[], states=[], report=False, render=None, inspect=False, save=None,
                view='Three-quarter', engine='eevee', samples=None, size='1600x1000')
    rest = args[1:]
    i = 0
    while i < len(rest):
        a = rest[i]
        def value():
            nonlocal i
            i += 1
            if i >= len(rest):
                raise SystemExit(f'{a} needs a value')
            return rest[i]
        if a == '--report':
            opts['report'] = True
        elif a == '--inspect':
            opts['inspect'] = True
        elif a == '--render':
            opts['render'] = value()
        elif a == '--save':
            opts['save'] = value()
        elif a == '--view':
            opts['view'] = value()
        elif a == '--engine':
            opts['engine'] = value()
        elif a == '--samples':
            opts['samples'] = int(value())
        elif a == '--size':
            opts['size'] = value()
        elif a == '--set':
            opts['sets'].append(value())
        elif a == '--state':
            opts['states'].append(value())
        else:
            raise SystemExit(f'Unknown option: {a}')
        i += 1
    return opts


def apply_sets(model, scene, sets):
    group = getattr(scene, kit.prop_name(model))
    units = {e[1]: e[7] for e in model.SCHEMA}
    for s in sets:
        key, _, v = s.partition('=')
        if key not in units:
            raise SystemExit(f'No parameter {key!r}')
        setattr(group, key, kit.to_stored(units[key], float(v)))


def apply_states(model, scene, states):
    view = getattr(scene, kit.state_name(model))
    for s in states:
        key, _, v = s.partition('=')
        if key == 'wall':
            view.show_wall = v.lower() in ('1', 'true', 'yes', 'show', 'on')
        else:
            setattr(view, key, v.upper())


def clear_default_scene():
    """The startup file's cube, light and camera aren't part of the piano."""
    for name in ('Cube', 'Light', 'Camera'):
        o = bpy.data.objects.get(name)
        if o is not None and o.parent is None:
            bpy.data.objects.remove(o)


def find_camera(name):
    for o in bpy.data.objects:
        if o.type == 'CAMERA' and o.name.lower().startswith(name.lower()):
            return o
    raise SystemExit(f'No camera {name!r}: ' + ', '.join(kit.CAMERAS))


def render(scene, opts):
    w, _, h = opts['size'].partition('x')
    scene.render.resolution_x, scene.render.resolution_y = int(w), int(h)
    scene.render.resolution_percentage = 100
    scene.camera = find_camera(opts['view'])
    if opts['engine'] == 'cycles':
        scene.render.engine = 'CYCLES'
        scene.cycles.samples = opts['samples'] or 128
        scene.cycles.use_denoising = True
        prefs = bpy.context.preferences.addons['cycles'].preferences
        try:
            prefs.compute_device_type = 'OPTIX'
            prefs.get_devices()
            for d in prefs.devices:
                d.use = True
            scene.cycles.device = 'GPU'
        except Exception:  # no supported GPU: render on the CPU
            scene.cycles.device = 'CPU'
    elif opts['engine'] == 'workbench':
        scene.render.engine = 'BLENDER_WORKBENCH'
    else:
        scene.render.engine = 'BLENDER_EEVEE'
        scene.eevee.taa_render_samples = opts['samples'] or 64
    scene.render.filepath = os.path.abspath(opts['render'])
    scene.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
    print(f'Rendered {scene.render.filepath}')


def inspect(model, scene):
    """Lists how the open .blend differs from what the script builds: the parameters changed from
    their defaults, then each part moved, turned, resized, reshaped, added or deleted by hand
    (compared with a build from the parameters the file's parts were last built with)."""
    import json
    units = {e[1]: e for e in model.SCHEMA}
    group = getattr(scene, kit.prop_name(model))
    defaults = kit.defaults(model.SCHEMA)
    built = json.loads(scene.get('piano_built_params', '{}'))
    print('Parameters changed from their defaults:')
    changed = False
    for key, d in defaults.items():
        v = getattr(group, key)
        b = built.get(key, v)
        if abs(v - d) > 1e-6 or abs(b - v) > 1e-6:
            unit = units[key][7]
            note = '' if abs(b - v) <= 1e-6 else f' (not rebuilt: the parts were built with {kit.to_shown(unit, b):.2f})'
            print(f'  {key} ({units[key][0]}: {units[key][2]}): {kit.to_shown(unit, d):g} -> '
                  f'{kit.to_shown(unit, v):.2f} {unit}{note}')
            changed = True
    if not changed:
        print('  none')
    current = {key: getattr(group, key) for key in defaults}
    for key, b in built.items():
        if key in defaults:
            setattr(group, key, b)

    # Set the edited objects aside under other names, build afresh from the same parameters, and
    # compare object by object (in world space, in cm).
    root = bpy.data.collections.get(kit.ROOT)
    edited = {}
    if root is not None:
        for o in root.all_objects:
            edited[o.name] = o
        for name, o in edited.items():
            o.name = f'edited:{name}'
        root.name = 'edited:Piano'
    kit.build(model, scene)
    fresh = {o.name: o for o in bpy.data.collections[kit.ROOT].all_objects}
    bpy.context.view_layer.update()
    for key, v in current.items():
        setattr(group, key, v)

    def cm(v):
        return f'({v.x * 100:.1f}, {v.y * 100:.1f}, {v.z * 100:.1f}) cm'
    print('\nParts (Blender axes: x to the treble, y away from the player, z up):')
    any_diff = False
    for name in sorted(set(edited) | set(fresh)):
        a, b = edited.get(name), fresh.get(name)
        if a is None:
            print(f'  {name}: deleted')
            any_diff = True
            continue
        if b is None:
            kind = a.type.lower()
            print(f'  {name}: added ({kind}) at {cm(a.matrix_world.translation)}')
            if a.type == 'MESH':
                pts = [a.matrix_world @ v.co for v in a.data.vertices]
                lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
                hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
                print(f'      spans {cm(lo)} to {cm(hi)}, {len(pts)} vertices')
            any_diff = True
            continue
        notes = []
        if a.hide_viewport != b.hide_viewport:
            notes.append('shown' if not a.hide_viewport else 'hidden')
        la, lb = a.matrix_world.translation, b.matrix_world.translation
        if (la - lb).length > 1e-4:
            notes.append(f'origin moved by {cm(la - lb)}')
        ra, rb = a.matrix_world.to_euler(), b.matrix_world.to_euler()
        if any(abs(x - y) > 1e-4 for x, y in zip(ra, rb)):
            notes.append('turned by (' + ', '.join(f'{math.degrees(x - y):.1f}' for x, y in zip(ra, rb)) + ') degrees')
        sa, sb = a.matrix_world.to_scale(), b.matrix_world.to_scale()
        if any(abs(x - y) > 1e-4 for x, y in zip(sa, sb)):
            notes.append('scaled by (' + ', '.join(f'{x / y:.3f}' for x, y in zip(sa, sb)) + ')')
        if a.type == 'MESH' and b.type == 'MESH':
            if len(a.data.vertices) != len(b.data.vertices) or len(a.data.polygons) != len(b.data.polygons):
                notes.append(f'reshaped: {len(b.data.vertices)} -> {len(a.data.vertices)} vertices, '
                             f'{len(b.data.polygons)} -> {len(a.data.polygons)} faces')
            else:
                moved = [(i, (a.matrix_world @ va.co) - (b.matrix_world @ vb.co))
                         for i, (va, vb) in enumerate(zip(a.data.vertices, b.data.vertices))]
                big = [(i, d) for i, d in moved if d.length > 1e-4]
                if big and not any('origin moved' in n or 'turned' in n or 'scaled' in n for n in notes):
                    worst = max(big, key=lambda t: t[1].length)
                    notes.append(f'reshaped: {len(big)} vertices moved, the most by {cm(worst[1])}')
            if a.data.materials[:1] != b.data.materials[:1]:
                names = [m.name if m else None for m in a.data.materials]
                notes.append(f'material {names}')
        if notes:
            any_diff = True
            print(f'  {name}: ' + '; '.join(notes))
    if not any_diff:
        print('  no differences')


def show_piano_tab(view):
    """Opens the sidebar on the Piano tab and, with `view`, points the 3D viewport the way the
    three-quarter camera looks (without looking through it)."""
    cam = bpy.data.objects['Three-quarter']
    found = False
    for window in bpy.context.window_manager.windows:
        for area in window.screen.areas:
            if area.type != 'VIEW_3D':
                continue
            space = area.spaces.active
            space.show_region_ui = True
            if view:
                space.clip_start = 0.01
                space.clip_end = 100
                r3d = space.region_3d
                r3d.view_perspective = 'PERSP'
                target = kit.bv((0, 0.6, 0))
                r3d.view_location = target
                r3d.view_rotation = cam.rotation_euler.to_quaternion()
                r3d.view_distance = (cam.location - Vector(target)).length
            for region in area.regions:
                if region.type == 'UI':
                    region.active_panel_category = 'Piano'
                    found = found or region.active_panel_category == 'Piano'
            area.tag_redraw()
    if not found:
        raise RuntimeError('The sidebar has no Piano tab yet')


def main():
    opts = parse(sys.argv)
    model = importlib.import_module(opts['model'])
    kit.register(model)
    scene = bpy.context.scene
    opened = bool(bpy.data.filepath)
    if not opened:
        clear_default_scene()
    kit.setup_scene(scene)
    apply_sets(model, scene, opts['sets'])
    apply_states(model, scene, opts['states'])
    if opts['inspect']:
        if not opened:
            raise SystemExit('--inspect needs a .blend file')
        inspect(model, scene)
        return
    if not opened or opts['sets']:
        report = kit.build(model, scene)
    else:
        kit.apply_view(model, scene)
        import json
        report = json.loads(scene.get('piano_report', '{"derived": [], "checks": []}'))
    if opts['report']:
        print(kit.report_text(report))
    if opts['render']:
        render(scene, opts)
    if opts['save']:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(opts['save']))
    if not bpy.app.background:
        # The window and its sidebar are ready a moment after the script runs: until then,
        # try again.
        tries = [0]

        def later():
            tries[0] += 1
            try:
                show_piano_tab(view=not opened)
            except Exception:
                return 0.5 if tries[0] < 20 else None
            return None
        bpy.app.timers.register(later, first_interval=0.5)


main()
