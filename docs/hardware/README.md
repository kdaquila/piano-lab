# Hardware

The physical side of piano-lab at home: the cabinet it lives in, and later notes on the PC, audio interface and speakers.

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

## The 3D model
[cabinet-model.html](cabinet-model.html) is an interactive three.js model of the concept. Drag to orbit, scroll to zoom, right- or middle-drag to pan. Like Blender's *Auto Depth*, orbiting turns around the surface point under the cursor, and zooming heads towards it. Its panel switches:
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
All in [textures/](textures/), all **CC0** (public domain, no attribution needed; listed here anyway). The ambientCG maps and the veneer scans were re-encoded smaller.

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
