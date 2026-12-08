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
| [4.2](#42-curves) | Curves: settings that vary along the keyboard become curves of points, with an editor | Done ([#44](https://github.com/kdaquila/piano-lab/pull/44)) |
| [4.3](#43-the-string-scale) | The string scale: each key's string as a piano maker chooses it (length, wire, winding), with presets; tension from the tuning, inharmonicity from the strings | Done ([#45](https://github.com/kdaquila/piano-lab/pull/45)) |
| [4.4](#44-the-hammer-strikes-the-string) | The hammer strikes the string: a felt hammer meeting the moving string, solved live, so the tone brightens with the hammer's speed | Done ([#46](https://github.com/kdaquila/piano-lab/pull/46)) |
| [4.5](#45-touch) | Touch: MIDI velocity to hammer speed through an adjustable curve, and the soft-to-loud range calibrated | Done ([#48](https://github.com/kdaquila/piano-lab/pull/48)) |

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

**Acceptance checks:**
- The default scale reproduces its published source key by key: every key's length, core and winding as published. The tension each key needs comes out within the range real scales use (roughly 500 to 1400 N a string), and the sum over the keyboard is close to the 20 tonnes or so quoted for a grand.
- Tension from tuning: for a plain string, T = 4 mu (L f)^2 with mu from the wire's density and diameter, checked against a published worked example (Chaigne, Chabassier and Duruflé's C#5 for a Steinway D: 32.55 cm, 0.92 mm, 687 N). A wound string's weight adds its copper winding, its stiffness only the core's.
- Inharmonicity from the strings: B = pi^3 E d^4 / (64 T L^2) (Fletcher, JASA 1964), on the core's diameter d. For the default scale, B lands within about 20% of step 3.1's fitted curve over the plain strings, and jumps up where the bass bridge ends, as measured on real pianos. The analysis measures the rendered partials and confirms both.
- `string.inharmonicity` scales B: 0 gives harmonic partials and 1 the strings' own, as before.
- Each preset sets every string curve at once, and the piano renders in tune with it. Changing a string setting while notes ring is click-free and takes effect from the next strike.
- Odd strings (a value far from any real piano, within the settings' ranges) render safely: in tune, no clipping or instability, the partials kept below the Nyquist frequency.
- Old settings files with `bassInharmonicityA0` and `bassInharmonicityFall` load, are reported as no longer used, and are dropped on the next save.
- Manual: you pick each preset and play it; switching changes the bass's character, and an odd string design you draw can be heard.

**Decided while building it:**
- **Three presets, each from a cited source:**
  - **Concert grand (the default):** a Steinway D, from Chabassier and Duruflé, *Physical parameters for piano modeling* (INRIA RT-0425, 2012), appendix A. Their scale is fitted through six strings measured on a Steinway D (D♯1, C2, F3, C♯5, G6, C7), smooth between them, and covers C1 to B7. A0 to B0 and C8 continue its trends.
    - Its wound strings are given as one equivalent string of a denser material. Each becomes a steel core of that diameter, which keeps its stiffness, wound with as much copper as brings its weight per metre to theirs. So their weight, stiffness and tension come out exactly as published.
  - **Smaller grand:** a Steinway B (211 cm), from Bogucki, Włodarczyk and Nurowski (*Archives of Acoustics* 50(3), 2025, Fig. 4), who took it from Steinway's service manual (Matthias, 1990). Every key, read from the figure's vector drawing: each wire lands on a standard piano-wire size and each winding on a round size.
  - **Upright:** a Nyström upright from the same paper, measured by its authors. It has 85 keys, A0 to A7; the top three continue its trend.
- **The physics, checked against them:**
  - Tension: T = 4 mu (L f)^2 reproduces the report's tensions to within 1%, and Chaigne, Chabassier and Duruflé's C♯5 (Vienna Talk 2015) to within 2%. The Steinway B's tensions run from 516 to 1356 N a string.
  - Inharmonicity: B = pi^3 E d^4 / (64 T L^2) over the plain strings lands within a few percent of step 3.1's fitted curve around the middle of the keyboard, and 10 to 25% below it in the top octave. Both grands break from the bass bridge at F2, where B jumps.
  - Materials: steel at 7850 kg/m³ with E = 2.02 × 10¹¹ Pa (the report's), and copper at 8920 kg/m³. A close winding of round copper wire weighs rho pi² w (d + w) / 4 a metre (w the winding wire's diameter, d the core's), pi/4 of a solid tube of the same size.
- **Settings:** `string.length` (mm), `string.coreDiameter` (mm), `string.windingDiameter` (mm) and `string.youngsModulus` (GPa) are curves; `string.woundStrings` is how many keys from A0 up are wound (a count, since a curve can't hold "none", its values being interpolated as logarithms). The winding curve runs over the wound keys only. Ranges only keep the engine safe: 10 mm to 10 m, 0.1 to 10 mm of core, 0.05 to 10 mm of winding, 1 to 1000 GPa.
- **Curves hold up to 88 points,** one on every key, so a published scale is written key by key (4.2's limit was 32). A run of equal values, such as the Steinway B's wires, keeps only its ends, which the curve already holds level between.
- **Tension and B together:** the tuner sets the first partial, at f0 sqrt(1 + B), so with c = (pi³ E d⁴ / 64 L²) / (4 mu L² pitch²), B = c / (1 - c) exactly. c is capped at 1/2 (B at most 1 before the `inharmonicity` scale), which keeps an absurd design's tension positive. Stretch tuning depends on B, and B on the tuned pitch, so the tuning is repeated until the pitches settle (a few rounds, to a billionth of a cent). No octave is tuned more than a semitone off 2:1 (real pianos stay within about 20 cents): strings far stiffer than any piano, which the settings allow, would otherwise tune the bass octaves whole octaves apart, as the review found.
- **What the concert grand changes:** its bass strings are less stiff than step 3.1's fitted curve (B about 0.6 to 0.8 of it below C2), so its bass stretches less: A0 is 8.7 cents flat, where it was 16.1, and C8 34.8 cents sharp (37.2). Over the plain strings B is within 20% of the fitted curve, up to 22% below it in the top octave. The stretch now dips by a fraction of a cent at the bottom keys and the bass break, where B does, as measured tunings do.
- **Data details:** the report's plain strings F2 to G#2 have densities a little off steel's (7589 to 7887 kg/m³, from its fit): here they're steel, moving their tension by under 3%. The Nyström's wire at F3 is 1.58 mm, between 1.13 mm wires, as the figure draws it.
- **Presets** are declared by the audio service with its settings (`piano-lab-audio schema` lists them, one per string scale, the concert grand's being the built-in values), and served at `GET /api/v0/settings/presets`. Choosing one sends its values as an ordinary change. The UI's **Strings** choice is on the main screen, for comparing by ear, and in Settings with each curve.
- **Old settings:** a section of the schema lists the names it no longer uses, with why, so the settings file reports `string.bassInharmonicityA0` and `string.bassInharmonicityFall` as no longer used (not as unknown), and drops them on the next save.
- **The analysis:** the sound tests compute tension, B and stretch from the presets as the schema lists them, independently of the engine's code, and check the rendered pitches and the measured B against them for every preset. Playing every key in turn now goes up by fifths: the analysis's 85 ms frames can't separate neighbouring bass keys' low partials, and with the new strings the A0 to A#0 step no longer showed as a new note.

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
- **The same loudness at the top:** the fastest hammer still makes the key peak near `string.gain`, so the keyboard stays balanced and nothing clips. (At the top keys the strike itself is the peak, and their ringing is quieter: see below.)
- **Cost kept in hand:** the strike is solved only while the hammer touches the string. The benchmark gains a worst case of many keys struck at once, and the plan records its cost.

**Acceptance checks:**
- A faster hammer gives a louder and brighter note, at the bottom, middle and top of the keyboard, measured with 4.1's brightness. The contact time shortens as the hammer speeds up, within the range measured on real pianos (a few milliseconds in the bass, well under one in the treble).
- The partials' levels are those the strike leaves, checked against an independent model of it. (This was "close to step 2.1's at forte"; it changed while building, as the built-in hammers became measured ones: see below.)
- The strike position's missing partials are still missing.
- Re-striking a ringing string is click-free, and the strike depends on the string's motion (a re-strike differs from a strike on a string at rest).
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free settings changes.
- Many keys struck at once stay well inside the CPU budget.
- Manual: you play it, and loud notes ring bright while soft ones are round, not just quieter.

**Decided while building it:**
- **The built-in hammers are measured ones:** Chaigne and Askenfelt's C2, C4 and C7 hammers (JASA 95(2), 1994, Table I), the keys between them in between and the keys beyond level: mass 4.9, 2.97 and 2.2 g, K 4e8, 4.5e9 and 1e12 N/m^p, p 2.3, 2.5 and 3.0. At full speed they stay on the string about 2.8 ms at C2 and 0.6 ms at C7. Settings: `hammer.mass` (now 0.5 to 50 g), `hammer.feltStiffness` (1e3 to 1e15) and `hammer.feltExponent` (1 to 5), each a curve. `hammer.stiffness` (a linear spring) and `string.attackT60` are reported as no longer used, with why, and dropped on the next save.
- **What it changes, measured against step 2.1's formula** (with an offline model at forte): A4 is much as before; the bass is brighter (A1's 2nd to 6th partials 5 to 8 dB up against its fundamental), and the top darker, as the measured hammers are softer there than the old formula's 0.7 ms contact. That is the real hammers' balance, so the acceptance check against step 2.1 was replaced by one against an independent model of the strike.
- **Velocity is the hammer's speed,** a straight line from 0.1 m/s to 6 m/s, as Boutillon measured from pianissimo to fortissimo (JASA 83(2), 1988; 0.11 to 6.83 m/s), until step 4.5's touch.
- **The string is its modes, each a mass mu L / 2 on a spring at its own frequency** (the string's weight from 4.3). Each mode's state is a point turning on a circle, as before, now in metres: its displacement and speed. The felt's force pushes each mode by sin(n pi b) at the strike point; the bridge hears each mode in proportion to its number, with alternate modes' signs flipped (the string's slope at the bridge, the far end from the hammer, T n pi / L cos(n pi)). The near end's slope, with no flips, would put a spike of twice the ringing's peak at the strike.
- **The contact is worked out in substeps,** a leapfrog (half a push, each mode's exact turn, half a push), which keeps the energy the hammer gives the string within 1% of what it loses, at any sample rate from 8 kHz to 384 kHz. Enough substeps are taken that the stiffest the felt gets, at the fastest hammer, is resolved (up to 256 a sample, in the treble). The hammer leaves when its felt is no longer squashed and it's moving away, or after 50 ms at most; until then it can bounce and strike again.
- **Every mode carries its whole decay each sample,** so the old level envelope, attack glide and regrowth are gone. A note is silent once its modes' summed size at the bridge falls below `string.silenceThreshold`.
- **`string.gain` is the true peak, the strike included** (the owner's choice): each key's output is scaled so the fastest hammer makes it peak at `gain`, over the contact and the first two periods of ringing after it, so nothing clips. Below the top octave the ringing is the peak, so the keyboard stays balanced. At the top, the push the bridge feels while the hammer touches is louder than the ringing (C8 keeps a few percent of the hammer's energy), so the top keys ring quieter: C8 by about 4 to 15 dB, depending on its strings. Much of that push is the model's: with only the few modes below the Nyquist frequency, it isn't smoothed out as the missing modes would smooth it. Adding the missing modes' share back as one static term made a sharp thump at every strike, which the click tests rejected, so the push the bridge feels during the contact moves to milestone 6, with the strike's knock.
- **The analysis numbers a note's overtones from the lowest up,** refitting B as it goes. A hard strike now sounds A0's partials up to the 64th, and high up a smaller B with every partial numbered one higher fits them as well, which the old fit (all numbered at once by a first guess) settled on: A0 measured 4.8e-5 for 5.5e-5.
- **Renders don't depend on the block size:** the modes are rounded to single precision every sample, so the same notes render the same whether in 1-sample or 8192-sample blocks.
- **The cost:** the benchmark's new worst case strikes all 88 keys at once at full speed; the 10 ms block that holds every contact takes about 58% of its time to render (this computer, 2026-12-03), against about 14% for the same 88 strings ringing. That's inside the budget for the one block it lasts, and a real chord strikes far fewer keys. If it gets tight, the substeps are the lever: they're sized for the stiffest the felt gets at the fastest hammer.

## 4.5 Touch

**What:** the player's keyboard and the piano's hammers agree on what soft and loud mean.

**Includes:**
- **An adjustable touch** (the owner's choice): MIDI velocity sets the hammer's speed through a curve, with settings for the slowest and fastest hammer and the curve's shape, from light to heavy. Keyboards differ in which velocities they send, so this is how piano-lab is matched to one; most piano software offers the same, e.g. Pianoteq's velocity curve.
- **The touch belongs to the keyboard, not the piano's sound:** its settings are apart from the ones the presets will hold (milestone 11), so changing piano never changes the touch. Pianoteq's users ask for exactly this.
- **A calibrated range:** with the built-in touch, pianissimo to fortissimo spans the dynamic range measured on real pianos (checked against a source while building).
- **In the web UI:** the touch settings, in the settings panel. A "play soft to loud" calibration, as Pianoteq has, belongs with milestone 11's calibration wizard.
- **The on-screen keyboard and the files:** the on-screen keys and MIDI files go through the same touch, so a render of a MIDI file sounds as that file played live does.

**Acceptance checks:**
- Velocity 1 and 127 give the slowest and fastest hammer, and the curve's shape moves the velocities between them, as set.
- Rendered across the velocities, level and brightness rise smoothly, with the built-in touch spanning the measured soft-to-loud range.
- Changing the touch applies to the next strike, without disturbing a ringing note.
- Manual: you play your own keyboard, adjust the touch until pianissimo and fortissimo come easily, and the piano responds to your playing.

**Decided before building it:**
- **Even in dB** (the owner's choice): with the built-in touch, each step of velocity adds the same number of decibels. A note's peak level rises in proportion to the hammer's speed (Goebl, Bresin and Galembo, JASA 118(2), 2005), so the speeds between the slowest and the fastest are spaced by a constant ratio, not a constant step. The light-to-heavy setting bends that curve.
- **One touch for every input** (the owner's choice): the MIDI keyboards, the on-screen keys and rendered files share one set of touch settings, in a `[touch]` section of its own. A touch per keyboard could be added later without breaking it.
- **Sliders and a live graph** (the owner's choice): the settings panel shows the touch curve, velocity across and level up, and marks each note played on it for a few seconds, so it's plain which velocities a keyboard sends. The audio service reports each note's velocity to the web server for it.
- **The gain follows the fastest hammer** (the owner's choice): velocity 127 always peaks at `string.gain`. A faster fastest hammer makes fortissimo brighter and the soft-to-loud range wider, but never clips.

**Decided while building it:**
- **The built-in touch runs from 0.25 m/s to 6 m/s.** Pianissimo is Goebl, Bresin and Galembo's (JASA 118(2), 2005, 0.25 m/s), fortissimo Boutillon's (JASA 83(2), 1988). Step 4.4's slowest, Boutillon's 0.1 m/s, gave spans of 41 dB in the bass to 59 dB at C8, the treble's pianissimo barely audible. The model's felt hardens with speed, more in the treble, so peaks grow faster than speed: rendered, the built-in touch spans about 31 dB at C2, 34 dB at C4, 39 dB at C6 and 46 dB at C8, against the 28 dB that peaks in proportion to speed would give, rising smoothly at every key. Settings: `touch.slowestHammer` and `touch.fastestHammer` (0.01 to 12 m/s) and `touch.weight` (-1 to 1; the curve's exponent is 4^weight).
- **Velocity 1 to 127:** the engine's velocity is the MIDI velocity over 127, so velocity 1 is the slowest hammer and 127 the fastest; the on-screen keys' 0-1 velocities are read the same way.
- **The analysis can't hear the softest notes:** its onsets miss notes much below -45 dB, so the sound-quality test reads each velocity's peak from the samples, one note per render, and its brightness where the analysis hears it.
