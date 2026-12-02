# Milestone 4: Hammer

**Goal:** a hammer that strikes the string. Until now, a note's partial levels came from a formula worked out once, when the keyboard was built, and velocity only scaled the volume: a soft note was a quieter copy of a loud one. A real hammer is a small mass covered in felt that gets stiffer the harder it's squashed. A faster hammer squashes it further, leaves the string sooner and excites more high partials, so a fortissimo is brighter, not just louder. This milestone simulates that strike, live, against strings described as a piano maker chooses them, and lets the touch be set to suit the keyboard playing it.

**Done when:**
- The analysis can see an attack: a constant-Q spectrogram, and each note's rise time and brightness over its attack.
- Settings that vary along the keyboard are curves, edited by dragging points over a keyboard.
- Each key's string is described as a piano maker chooses it: its length, its wire and its winding, with presets. Its tension follows from its tuning, and its inharmonicity from all of them.
- Each strike is a felt hammer meeting the moving string, solved sample by sample while they touch. The tone's brightness and the contact time follow the hammer's speed, measured by the analysis and checked by the sound-quality tests.
- MIDI velocity sets the hammer's speed through an adjustable touch, so soft and loud land where the player's fingers expect.
- The benchmark stays within budget.

**What it won't sound like yet.** Loud notes ring brighter and soft notes rounder, and the attack has the shape of a real strike. Later milestones still have to add these:
- The two or three strings of a note beating against each other and dying away in two stages (milestone 5).
- The knock of the strike and the key, and the soundboard's body and the sympathetic ringing of other strings (milestone 6).

## Steps

| Step | What | Status |
|---|---|---|
| [4.1](#41-analysis-for-attacks) | Analysis for attacks: a constant-Q spectrogram, and each note's rise time and brightness over its attack | Done ([#43](https://github.com/kdaquila/piano-lab/pull/43)) |
| [4.2](#42-curves) | Curves: settings that vary along the keyboard become curves of points, with an editor | In review |
| [4.3](#43-the-string-scale) | The string scale: each key's string as a piano maker chooses it (length, wire, winding), with presets; tension from the tuning, inharmonicity from the strings | Not started |
| [4.4](#44-the-hammer-strikes-the-string) | The hammer strikes the string: a felt hammer meeting the moving string, solved live, so the tone brightens with the hammer's speed | Not started |
| [4.5](#45-touch) | Touch: MIDI velocity to hammer speed through an adjustable curve, and the soft-to-loud range calibrated | Not started |

## 4.1 Analysis for attacks

**What:** the analysis sees what happens in a note's first moments, which the hammer is all about.

**Includes:**
- **A constant-Q spectrogram:** the window shrinks as the frequency rises, so every partial is drawn as a line of even width in semitones and onsets are sharp in the treble. Today's spectrogram uses one 85 ms window for every frequency, which blurs every onset into a broad band ([1.1](milestone-1.md#11-audio-analysis-for-agents)). `npm run analyze` draws it, in place of the old one or beside it (decided while building).
- **Per-note attack measurements,** reported with each note:
  - **Rise time:** how long the note takes to reach its peak.
  - **Brightness over the attack:** how the balance of high and low partials changes over the first tens of milliseconds, e.g. the spectral centroid relative to the note's fundamental. This is what tells a hard strike from a soft one.
- **Tested on synthetic sounds** with known attacks before it's trusted on renders, as in [1.1](milestone-1.md#11-audio-analysis-for-agents).

**Acceptance checks:**
- On synthetic tones with known envelopes and spectra, the rise time and brightness come out within a few percent, at the bottom, middle and top of the keyboard.
- The constant-Q spectrogram of a render shows each onset sharp in time and A0's low partials still apart.
- Every existing analysis test still passes, and the measurements of existing renders don't change.
- Today's piano, measured: its brightness doesn't change with velocity (the problem this milestone fixes), and its rise time follows `string.attackT60`.

**Decided while building it:**
- **The constant-Q spectrogram replaces the old one.** Each quarter octave has its own Hann window, 34 periods of its lowest frequency long (enough to part notes a semitone apart), between 1 ms and 0.4 s. Onsets blur by about 6 ms at 6 kHz and 50 ms at 700 Hz, and up to 0.4 s in the low bass, where A0's partials need it to stay apart. It's drawn in 48 rows an octave from 20 Hz; each column keeps the loudest frame it spans, so short attacks still show on long renders.
- **The rise time** is 10% to 90% of the note's peak amplitude, from a level measured over whole periods of the note, at least 5 ms. Over a single period, a stiff string's partials (not quite whole multiples of it) make the level ripple and the rise read several percent long, so rises shorter than about 5 ms read as about 4 ms. The hammer's contact is told better by the brightness, which is what step 4.2 checks.
- **The brightness** is the spectral centroid as a multiple of the note's lowest pitch, every 10 ms for the first 100 ms, each over four periods, so neighbouring harmonics don't overlap in the window. Partials still ringing from earlier notes count too: in windows this short, what was ringing can't be taken away reliably. The tests measure notes played on their own.
- **The strike's noise moves to milestone 6,** with the knock it would measure. Measured as the energy between a note's partials around its onset, the note's own start reads as noise (its partials switching on spread across the spectrum), and in the bass no window is both short enough for the strike and long enough to keep the partials apart. A real knock is mostly the key and the soundboard's low thump, so what to measure is better decided alongside it.

## 4.2 Curves

**What:** settings that differ from key to key become curves: a few points along the keyboard, with a smooth curve between them, edited by dragging the points. Until now each was a value at A0 and one at C8, spread evenly between on a log scale, which can't draw a bend, a step or a region. The string scale (4.3) needs exactly those: a piano's bass strings jump in weight where their winding starts. It's the owner's choice, over formula sliders or a per-key table.

**Includes:**
- **A curve** is 1 to 32 `[key, value]` points, keys as MIDI note numbers in order. Between points it's a monotone cubic through the values' logarithms (Fritsch and Carlson, SIAM J. Numer. Anal. 1980, as SciPy's `PchipInterpolator`): smooth, never past the points either side, so equal steps are equal ratios. Two points make the old straight line on a log scale; points on neighbouring keys make a step. Level beyond the ends.
- **The existing pairs become curves,** whose defaults draw the same lines, so the piano sounds as before: `hammer.strikePosition`, `hammer.mass`, `hammer.stiffness` and `string.decayT60`. The bass-inharmonicity settings stay as they are: 4.3 replaces them.
- **Through every layer:** a `curve` kind of setting in the engine's field tables, the audio service's schema and the service pipe, the web API (`CurveValue`), `settings.toml` (`mass = [[21, 11], [108, 3.5]]`) and the web UI. The web server checks every curve before the audio service sees it, and both sides check the same rules.
- **Old settings files still work:** `massLow`/`massHigh` and the like are read into their curve (its ends), reported in the log, and written back as the curve.
- **The editor,** in the settings panel under *Voicing along the keyboard*: each curve as a summary and a small drawing that opens it over a keyboard, on a log scale. Drag a point to move it, tap to add one, hold one (by finger or pen) to remove it; the chosen point's key and value can be typed, and the points take the keyboard (arrows, Delete). Changes are heard from the next strike, as the hammer settings were.
- **Bulk editing and presets:** a curve is the bulk edit. Presets of whole designs (a concert grand, a smaller grand, an upright) come with the string scale (4.3), where they have something to set.

**Acceptance checks:**
- A two-point curve gives the old low/high setting's values on every key, and the default piano renders as before.
- Between points, curves match SciPy's `PchipInterpolator` on the logarithms, in the engine and in the web UI, and never overshoot their points.
- A bad curve (no points, too many, keys off the keyboard, out of order or repeated, a value out of range, a point that isn't a pair) is refused with a message naming the point, by the web server and by the audio service. The fuzz tests cover curves in the service pipe and in `settings.toml`, including the old names.
- An old settings file's low/high settings are read into their curves, reported, and written back as curves.
- In the web UI, a point can be moved by finger, by keyboard and by typing, added by a tap and removed by holding it, each change sent as the whole curve.
- Manual: you open *Voicing along the keyboard*, shape a curve (e.g. the decay time), and hear the change on the next notes.

**Decided while building it:**
- **The editor's scale fits the curve,** a factor of 3 beyond its values either side and at least a factor of 10 in all, within the setting's range, and holds still while a point is dragged, so the point stays under the finger. Some ranges span five decades (felt stiffness, 100 to 10 million N/m), which would squash any one piano's curve flat.
- **An empty list is a curve with no points.** JSON can't tell an empty list of names from an empty curve, so both sides read `[]` as a list, and a curve's setting says it needs a point.
- **The key constants moved** to their own header (`engine_core/keys.hpp`), so curves can use them without the keyboard's.

## 4.3 The string scale

**What:** each key's string described as a piano maker chooses it, so the hammer (4.4) meets a string of the right weight and the tone follows the choices.

**Includes:**
- **The strings' design, as curves (4.2):** each key's speaking length, wire (core) diameter and winding (none, or copper over the core, its diameter), and the wire's Young's modulus (steel by default). A string's weight per metre comes from its wire and winding; the bass strings' jump where the winding starts is a step in the curves.
- **Tension from the tuning:** the tension each string needs to sound its tuned pitch, as a tuner sets it. Stretch tuning and the temperament move it slightly, as on a real piano.
- **Inharmonicity from the strings** (the owner's choice): from the core's diameter, the length and the tension (Fletcher, JASA 1964); the winding adds weight but almost no stiffness. It replaces step 3.1's fitted curve (Rigaud, David and Daudet) and its bass settings; `string.inharmonicity` stays, as a scale on it. The default scale lands close to today's, checked with the analysis.
- **Presets** of whole string designs: a concert grand (the default, from a published scale, cited), and others such as a smaller grand and an upright, each setting every curve at once.
- **Non-physical values are allowed:** the settings only keep the engine safe, so odd strings can be tried by ear in A/B/X tests.

**Acceptance checks:** to be written when the step starts.

## 4.4 The hammer strikes the string

**What:** each strike is a felt hammer flying into the string and bouncing off it, simulated live.

**Includes:**
- **The hammer:** a mass with a felt that pushes back harder the more it's squashed, as force = K x^p (x the compression, p from about 2 to 3.5 on real hammers; Hall and Askenfelt, and Russell's measurements). The hammer's mass, K and p are curves along the keyboard (4.2).
  - Stulov's hysteretic felt (it pushes back less as it recovers than as it's squashed) is a smaller refinement. It's added if the measurements show the plain power law misses something.
- **Solved live, against the moving string** (the owner's choice), as Bank, Zambon and Fontana's real-time modal piano does (IEEE TASLP 2010), the string's push-back from its weight and tension (4.3):
  - While the hammer touches the string, the force is worked out each sample from the hammer's position and the string's at the strike point, and pushes on each of the string's modes as the strike position's node pattern allows.
  - The hammer leaves when the felt is no longer squashed. In the treble it may bounce and strike again within the same blow, as real hammers can.
  - Re-striking a ringing string meets a moving string, so the result depends on what it was doing, as on a real piano.
  - The contact lasts a few milliseconds at most, so the extra work is brief. The rest of the time the string renders as it does now.
- **What it replaces:**
  - The partials' starting levels from a fixed contact time (step 2.1's formula). The contact time now comes out of the strike, shorter for a faster hammer.
  - `string.attackT60`'s glide toward the struck level: the strike shapes the attack itself.
  - Velocity as a plain volume scale: velocity becomes the hammer's speed (step 4.5 gives it its curve; until then a straight line over real hammers' range, about 1 to 6 m/s).
- **The same loudness at the top:** the fastest hammer still makes the key peak near `string.gain`, so the keyboard stays balanced and nothing clips.
- **Cost kept in hand:** the strike is solved only while the hammer touches the string. The benchmark gains a worst case of many keys struck at once, and the plan records its cost.

**Acceptance checks:**
- A faster hammer gives a louder and brighter note, at the bottom, middle and top of the keyboard, measured with 4.1's brightness. The contact time shortens as the hammer speeds up, within the range measured on real pianos (a few milliseconds in the bass, well under one in the treble).
- At the hammer's speed for the old full velocity, the partials' levels are close to step 2.1's, so the defaults still sound like the same piano at forte.
- The strike position's missing partials are still missing.
- Re-striking a ringing string is click-free, and the strike depends on the string's motion (a re-strike differs from a strike on a string at rest).
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free settings changes.
- Many keys struck at once stay well inside the CPU budget.
- Manual: you play it, and loud notes ring bright while soft ones are round, not just quieter.

## 4.5 Touch

**What:** the player's keyboard and the piano's hammers agree on what soft and loud mean.

**Includes:**
- **An adjustable touch** (the owner's choice): MIDI velocity sets the hammer's speed through a curve, with settings for the slowest and fastest hammer and the curve's shape, from light to heavy. Keyboards differ in which velocities they send, so this is how piano-lab is matched to one; most piano software offers the same, e.g. Pianoteq's velocity curve.
- **The touch belongs to the keyboard, not the piano's sound:** its settings are apart from the ones the presets will hold (milestone 8), so changing piano never changes the touch. Pianoteq's users ask for exactly this.
- **A calibrated range:** with the built-in touch, pianissimo to fortissimo spans the dynamic range measured on real pianos (checked against a source while building).
- **In the web UI:** the touch settings, in the settings panel. A "play soft to loud" calibration, as Pianoteq has, belongs with milestone 8's calibration wizard.
- **The on-screen keyboard and the files:** the on-screen keys and MIDI files go through the same touch, so a render of a MIDI file sounds as that file played live does.

**Acceptance checks:**
- Velocity 1 and 127 give the slowest and fastest hammer, and the curve's shape moves the velocities between them, as set.
- Rendered across the velocities, level and brightness rise smoothly, with the built-in touch spanning the measured soft-to-loud range.
- Changing the touch applies to the next strike, without disturbing a ringing note.
- Manual: you play your own keyboard, adjust the touch until pianissimo and fortissimo come easily, and the piano responds to your playing.
