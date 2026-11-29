# Hardware

The physical side of piano-lab at home: the cabinet it lives in, and later notes on the PC, audio interface and speakers.

There are two concepts for the cabinet: the **upright** below, and a **short grand**, a newer candidate that is still being shaped. Neither has replaced the other yet.

## The short grand concept (candidate)
The front half of a baby grand, cut off short at the back: the elegance of a grand or a modern upright, with what a digital piano needs built in. A closed, solid-wood front and no visible fabric, so it reads as a piano in a living room, not as a speaker cabinet. Its model is built in Blender by a script, [blender/grand.py](blender/grand.py): see [The Blender models](#the-blender-models).

At 61 cm deep it is roughly the front 40% of a baby grand: on a 155 cm (5'1") grand the treble side runs straight for about 61 cm before it bends, and the front legs stand about 35 cm behind the front. So the bent side here is shortened, and the legs stand further forward than a grand's.

### The idea so far
- **Shape:** the front of a grand: a straight bass side, and a treble side that bends in like a grand's bent side and rounds into a straight back. Total depth about 61 cm (24") as the goal and 91 cm (36") at most; the model starts at 61 cm.
- **Grand proportions:** the key tops at 72 cm and 99 cm overall with the lid closed, as on a Yamaha GB1K (its spec sheet gives 99 cm high, 146 cm wide, 151 cm deep).
- **Arms and keyslip:** the arms reach out about 17.5 cm in front of the case at key level, rounded at the front, and meet the case's upright front edge in a hollow curve, as on a grand. A keyslip along the front of the keys hides the keyboard's front edge; it lifts off, as on a real piano, to slide the keyboard out. The arms are narrower than a grand's (6.5 cm, not about 12), because the keyboard's body is wider than its keys.
- **A hinged fallboard:** open, it stands about 18 cm tall behind the keys, hiding the keyboard's back and buttons, which slide in under it. Closed, it lies over the keys, its front flap resting on the keyslip; behind it, a dark panel closes off the inside, where a grand would show its action.
- **A fixed strip at the front of the case top** (14 cm deep), with a board under its front edge that comes down to just above the open fallboard, so the front reads as closed and solid.
- **A large, sturdy music desk** (84 × 28 cm) for music, a phone or a tablet, standing on the strip with a support behind it; its top is about 126 cm off the floor. It folds back flat onto the strip and the lid, about 5 cm thick with its lip. Standing up, it stays over the strip, so the lid opens without it; folded, it has to be raised before the lid opens.
- **A one-piece lid** behind the strip, hinged along the bass side as on a grand and opening on a prop that stands on the treble side of the rim. Closed, it's flat, so things can stand on it. A grand's folding front lid was set aside: folded back, it would overhang the bent side, which on this short case curves in right behind it. A music desk riding on the lid was set aside too: opening the lid would tip it.
- **Three legs and a lyre:** tapered square legs under leg blocks, two under the arms and one at the back, each on a brass twin-wheel caster (so the upright's caster mounting question doesn't arise). The front legs stand as far back as stability allows (19 cm behind the arm fronts at 61 cm deep). A modern, simple lyre: two straight posts, a pedal box and one brace back to the case.
- **Speakers fire down** through fabric-covered openings in the case bottom, hidden, and independent of the room: the floor is always the same distance away, set by the legs, where a wall behind could be anywhere. A grand's soundboard radiates downwards too, so this is how a grand sounds with its lid closed.
- **Inside:** the PC on its long edge against the back, the speakers either side of it, and the amplifier and the interface in front of it, all behind the keyboard's body. The treble side can only bend in behind the keyboard, which the checks enforce.

### Open questions
- **Treble firing down** arrives mostly by reflection off the floor, so it will be softer than the bass and mids, and a rug would soak up some of it. A quick test before any wood: speakers about 60 cm up, facing down onto the real floor, playing rendered pieces. EQ tuned for the fixed height, and maybe a small hidden path towards the player, can make up for it.
- **Which drivers**, and whether this means four amplified channels and a crossover, perhaps in piano-lab itself. The speakers in the model are placeholder boxes.
- **Wood:** solid wood, as traditional pianos are built, rather than the upright's sheet plywood.

## The cabinet concept
A piece of living-room furniture that looks like an upright piano. Inside it are a PC running piano-lab, an amplifier, an audio interface and speakers, and a shelf holds a MIDI keyboard. Nothing in it should look like a studio.

| Closed | X-ray (front panels see-through) |
|---|---|
| ![The cabinet, closed, in walnut with sheet music on the shelf](cabinet-closed.jpg) | ![The same view with the fabric and upper panel see-through, showing the gear inside](cabinet-xray.jpg) |

### Decisions so far
- **Shape:** an upright piano, always against a wall, with an open back. The open back lets the speakers and the electronics breathe, and gives access from behind.
- **Built from plywood:** one sheet thickness (18 mm plywood) for every panel, shelf and frame part, with flush, square edges and no overhangs, so it can be cut from sheets and butt-jointed.
- **Size:** compact: 143.1 cm wide, 28 cm deep (54.3 cm including the cheek blocks), 1.00 m tall to under the lid. The speakers set the depth: their setback behind the front, their own depth and 2 cm behind them.
- **Upper panel:** slanted back 15 degrees, one seamless panel that lifts off (hidden clips or magnets), as on a real upright.
- **Upper section:** 21.4 cm tall, sized for a tablet in landscape to clear the lid. Sheet music may stand taller than the lid.
- **No built-in screen.** A phone or tablet running the web UI rests on the music shelf, where sheet music would go. It reaches piano-lab over the local network, not `localhost`, so this cabinet needs [network mode](../plan/milestone-0.md#09-network-mode-and-pairing) (plan step 0.9).
- **Electronics:** a Mini-ITX PC (about 7.6 × 25 × 36 cm) stands on its long edge on the plinth, between the speakers and against the back frame. A Fosi amplifier and a Focusrite Scarlett audio interface sit behind the slanted upper panel, on the music shelf, which is one board running through to the open back.
- **Speakers:** Polk ES15s in the lower corners, facing straight forward (not tilted) behind acoustically transparent fabric. The knee board is fabric except a narrow wooden panel (about 5 cm) above the pedals, like a grand piano's pedal lyre. Rear-only speakers were set aside: aimed into the wall, the treble would likely be dull and uneven.
- **Keyboard:** a sturdy shelf takes a range of 88-key keyboards. Their own buttons are ignored except power, which is reached under the overhang. There is no fallboard: the music shelf floats above the back ends of the keys, 1.6 cm above the black keys, so the keyboard slides in and out underneath.
- **Style:** curved cheek blocks inspired by a Boston upright, flush with the top of the shelf; straight legs; brass pedals, and brass twin-wheel casters (1¾" wheels, 2" across the pair) that stand the cabinet 5.1 cm off the floor; a walnut veneer finish (silver oak and polished black are the alternatives).

### Not decided yet
- **Component sizes other than the PC are placeholders.** The speakers, amplifier, audio interface and keyboard are rough guesses, not checked against spec sheets. Measure them before designing any wood around them.
- How the speakers are damped and decoupled inside the cabinet.
- One-button power (turning everything on and off in order) is left for a later version.

## The Blender models
The cabinet models are moving from three.js to Blender, so that the design can be worked on in both directions: Claude writes the scripts that build a model, and the owner looks at it, changes it and points at things in Blender itself. The short grand has moved; the upright is next, and its three.js model (below) stays until then.

**The script is the source of truth.** Everything in the scene is built by [blender/](blender/): [kit.py](blender/kit.py), the toolbox the models share (parameters, the Piano tab, geometry, materials, the room), and one file per model ([grand.py](blender/grand.py)). A saved `.blend` file is never the design, only a way to show a change: Claude reads what changed and folds it into the script, as parameters or new parts.

### Opening it
Blender 5.3 or newer, found under `Program Files\Blender Foundation` (the newest version there), or wherever the `BLENDER` environment variable points.

```powershell
npm run blender -- grand
```

Blender opens with the model built and the **Piano** tab open in the sidebar (press N if the sidebar is hidden). Blender's splash screen shows first; click anywhere to close it. A saved file opens as it was saved, with the Piano tab, without rebuilding:

```powershell
npm run blender -- grand D:\designs\my-idea.blend
```

### The Piano tab
- **Rebuild** builds the model again from the parameters, replacing every part (and any hand edits to them). Changing a parameter doesn't rebuild by itself, so hand edits aren't lost by accident. **Reset parameters** puts every parameter back to its default (then Rebuild).
- **View:** the moving parts (**Fallboard** open or closed, **Lid** closed or open on its prop, **Music desk** up or folded down), what stands **On the music desk** (nothing, a phone, a tablet or sheet music), the **Finish** (walnut, silver oak or polished black) and **Show wall**. These change the model at once, without a rebuild. The camera buttons look through the named cameras: three-quarter, player, front, side and top.
- **Checks** turn the design rules into margins, such as "the tablet fits the music desk": the margin first, then the minimum wanted, then the rule. A failing check turns red, and the heading counts the failures. **Derived** lists the dimensions that follow from the parameters. Both update on Rebuild.
- **The parameter folders** (Case, Bent side, Arms and keyslip, ...): every design dimension, in the scene's units (centimetres) and degrees. Right-click a value and choose *Reset to Default Value* to put one back.

Blender's own tools do the rest: X-ray (Alt+Z) to see inside, the Material Preview and Rendered views, F12 to render a still (Cycles is Blender's path tracer, so there's no separate path-traced still), and measuring with the Measure tool.

### Showing Claude a change
Change anything: parameters, or the parts themselves (move, rotate or scale a part, edit its vertices, delete it, add a new one, even a rough box standing in for an idea). Then save the file anywhere (outside the repository, or in a folder git ignores) and give Claude its path, with a screenshot if it helps. Claude runs `--inspect` on it (below), which lists every parameter changed from its default (and any not yet rebuilt), then every part that was moved, turned, scaled, reshaped, deleted or added, with the numbers, compared with what the script builds.

### How the scripts are written
The scripts keep to the parts of Blender whose result Claude can know exactly from the text:
- **Used:** meshes whose vertices and faces the script writes out (boxes, outlines extruded into flat parts, profiles extruded sideways, solids of revolution, rods), empties as hinges with the moving parts parented to them, collections to group the parts, plain Principled BSDF materials with image textures, named cameras, custom properties for the parameters, and the Piano tab's panels and operators.
- **Not used:** modifiers (bevel, boolean, subdivision, array, mirror ...), Geometry Nodes, constraints and drivers. Their result depends on evaluation the script can't see.
- **Type-checked:** `npm run check` checks the scripts with ruff and with mypy in strict mode, against [fake-bpy-module](https://github.com/nutti/fake-bpy-module)'s stubs of Blender's Python API (pinned in [pyproject.toml](blender/pyproject.toml); `npm run format:blender` formats them). A misspelled or misused Blender API call fails the gate without Blender being installed. There is no 5.3-specific stub package yet, so the stubs come from a Blender daily build close to 5.3; the headless runs remain the final word on what 5.3 accepts. Where the stubs can't know a value (enums Blender fills at runtime, such as colour spaces and render engines), the scripts say so in a comment.
- Every part's origin is the middle of its bounding box, and its faces shade smooth except where they meet at more than 30 degrees, which become sharp edges: set in the mesh data, not by a modifier.

The models are written in the three.js models' coordinates (x across, y up, z towards the player); `kit.bv` turns them into Blender's, where z is up and the player stands on the -y side, so Blender's Front view (numpad 1) looks at the keys.

For agents, the same command runs headless (the options are listed in [main.py](blender/main.py)): `--report` prints the derived dimensions and the checks, `--render out.png --view player` renders a still (`--engine eevee`, the default, or `cycles`), `--set key=value` and `--state lid=open` set parameters and switches, `--save out.blend` saves the scene, and `npm run blender -- grand my-idea.blend --inspect` lists a saved file's changes. Blender isn't part of `npm run check`.

Not carried over from the three.js model, all cosmetic: the 1 mm rounding on box edges, the drawn plugin screen on the phone and tablet (now a plain glowing screen) and the staves on the sheet music (now plain pages).

## The upright's three.js model
[cabinet-model.html](cabinet-model.html) is an interactive three.js model of the upright concept, until it moves to Blender. It keeps its own settings in the browser. Drag to orbit, scroll to zoom, right- or middle-drag to pan. Like Blender's *Auto Depth*, orbiting turns around the surface point under the cursor, and zooming heads towards it. Its panel switches:
- **X-ray:** makes the fabric and front panels see-through, to show the gear inside.
- **Show wall:** shows or hides the wall behind the piano.
- **Finish:** walnut, silver oak or polished black.
- **On the shelf:** nothing, a phone, a tablet or sheet music. The phone and tablet show a mock-up of a piano plugin screen.
- **Frame:** shrinks the view to 75% or 50% of the window, centred, at the same sharpness. Fewer pixels draw faster, which matters most for the path-traced still (50% is a quarter of the pixels); *Save PNG* then saves the smaller image.
- **Path-traced still:** switches from the real-time view to a path tracer, which refines the same view sample by sample, with soft shadows, true reflections and light bouncing between surfaces, up to the chosen number of **Samples**. With **Denoise** on, it works like Blender's viewport denoising: [Open Image Denoise](https://github.com/RenderKit/oidn) (OIDN), guided by albedo and normal passes, cleans the image at 4, 8, 16 … samples up to the chosen count. The real-time view stays up until the first denoised frame is ready; each one is then swapped in whole and stays on screen while the next batch renders, so the picture never shows grain or a half-finished denoise, and only gets sharper; 16 to 64 samples already look finished. The status shows the samples so far and the time since the render started (compiling included); with denoising on, a second line says which denoised frame is on screen, when it arrived, and when the next one is being denoised. *Save PNG* downloads the image on screen (the latest denoised frame, when denoising). While it is on, the view is locked so the render isn't disturbed: the mouse zooms and pans the picture on screen instead of moving the camera (scroll zooms towards the cursor, up to 32×, with crisp square pixels from 2× up to judge noise and fine detail; drag pans; double-click fits it back). To look from somewhere else, switch it off, orbit, and switch it on again. Changing a setting starts it over.
- **Reset view:** the view (where the camera is and what it orbits around) is kept in the browser across reloads. This button goes back to the default view.

The panel's settings (X-ray, wall, finish, what is on the shelf, the frame size, and the still's samples and denoising) are kept across reloads too. The path-traced still itself always starts off, because switching it on loads and compiles a lot.

### Parametric: every dimension is a slider
The model is built entirely from named parameters, so it can be tweaked without touching the code. The way of working: Claude builds the geometry from reference photos or descriptions, and the owner fine-tunes it with the sliders.
- **Dimensions panel** (top right): every design dimension in centimetres or degrees, in folders by part (cabinet, lid, upper section, cheek blocks, pedals, gear, ...). Moving a slider rebuilds the model at once. Changed values are highlighted, and double-clicking a value's name puts it back to its default.
- **What has no slider:** derived dimensions, which follow from the others (the upper section's height, for example, comes from the overall height and the music shelf height), and cosmetic numbers such as edge rounding and bevels.
- **Left panel:** a fixed-width panel in folding sections (View, Path-traced still, Derived, Checks); which ones are open is kept across reloads. *Derived* lists the derived dimensions, read-only; *Checks* turns the design rules into margins, such as "the tablet clears the lid by at least 1 cm". A failing check turns red, and the Checks heading counts the failures, so they show even with the section folded.
- **Values:** *Copy changed values* puts the changed values on the clipboard as JSON, to paste into a chat or an issue. *Paste values* loads a set back (anything not in it returns to its default), and *Reset to defaults* starts over. Tweaks are also kept in the browser across reloads, unless a new version of the file changes that value's default.

The defaults in the file are the current design. To adopt a set of tweaks, paste the changed values to Claude, who commits them as the new defaults.

### Materials and light
The wood, floor, speaker fabric and brass use photographed textures (colour, surface bumps and glossiness), mapped at their real size, and the room light and reflections come from an HDRI photo of a living room. The wood scans are raw, unfinished veneer, so each finish tints them darker, the way oil and lacquer darken real wood. The black finish is plain polished lacquer, with no visible grain.

The path-traced still runs on **WebGPU**, so it needs a browser that has it (a recent Chrome or Edge). Where WebGPU is missing, as on many phones, the switch is hidden; the real-time view works anywhere. The first switch loads the path tracer and the denoiser's weights (about 2 MB) and compiles them, which takes some seconds; on integrated Intel graphics, 16 denoised samples take about 20 seconds in all.

### Textures
All in [textures/](textures/), used by the Blender models and the three.js model alike, all **CC0** (public domain, no attribution needed; listed here anyway). The ambientCG maps and the veneer scans were re-encoded smaller.

| Files | Used for | Source |
|---|---|---|
| `walnut_veneer_02_*_2k.jpg` | Walnut finish | [Walnut Veneer 02](https://polyhaven.com/a/walnut_veneer_02), Poly Haven |
| `silver_oak_veneer_01_*_2k.jpg` | Silver oak finish | [Silver Oak Veneer 01](https://polyhaven.com/a/silver_oak_veneer_01), Poly Haven |
| `laminate_floor_02_*_1k.jpg` | Floor | [Laminate Floor 02](https://polyhaven.com/a/laminate_floor_02), Poly Haven |
| `fabric030_*_1k.jpg` | Speaker fabric | [Fabric 030](https://ambientcg.com/a/Fabric030), ambientCG |
| `metal009_*_1k.jpg` | Brushed brass (bumps and glossiness; the colour is the material's) | [Metal 009](https://ambientcg.com/a/Metal009), ambientCG |
| `lebombo_2k.exr` | Room light and reflections | [Lebombo](https://polyhaven.com/a/lebombo), Poly Haven |

### Opening it
The page loads its textures from the `textures` folder, which browsers block for pages opened as local files. Serve the `docs/hardware` folder with any static file server, for example `python -m http.server --directory docs/hardware`, and open `http://localhost:8000/cabinet-model.html`.

It loads **three.js 0.187.0**, **three-gpu-pathtracer 0.0.28** (its WebGPU path tracer, with **three-mesh-bvh 0.9.18**, the version it was built against) and **oidn-webgpu 0.6.1** from the jsDelivr CDN, pinned to those exact versions, plus OIDN's `rt_hdr_alb_nrm` weights from the [oidn-webgpu repository](https://github.com/pissang/oidn-webgpu) at the same version (Apache 2.0). So it needs an internet connection. It's a design sketch, not part of piano-lab: nothing builds or tests it.
