# Milestone 4: Hammer

**Goal:** a hammer that strikes the string. Until now, a note's partial levels came from a formula worked out once, when the keyboard was built, and velocity only scaled the volume: a soft note was a quieter copy of a loud one. A real hammer is a small mass covered in felt that gets stiffer the harder it's squashed. A faster hammer squashes it further, leaves the string sooner and excites more high partials, so a fortissimo is brighter, not just louder. This milestone simulates that strike, live, and lets the touch be set to suit the keyboard playing it.

**Done when:**
- The analysis can see an attack: a constant-Q spectrogram, and each note's rise time and brightness over its attack.
- Each strike is a felt hammer meeting the moving string, solved sample by sample while they touch. The tone's brightness and the contact time follow the hammer's speed, measured by the analysis and checked by the sound-quality tests.
- MIDI velocity sets the hammer's speed through an adjustable touch, so soft and loud land where the player's fingers expect.
- The benchmark stays within budget.

**What it won't sound like yet.** Loud notes ring brighter and soft notes rounder, and the attack has the shape of a real strike. Later milestones still have to add these:
- The two or three strings of a note beating against each other and dying away in two stages (milestone 5).
- The knock of the strike and the key, and the soundboard's body and the sympathetic ringing of other strings (milestone 6).

## Steps

| Step | What | Status |
|---|---|---|
| [4.1](#41-analysis-for-attacks) | Analysis for attacks: a constant-Q spectrogram, and each note's rise time and brightness over its attack | Not started |
| [4.2](#42-the-hammer-strikes-the-string) | The hammer strikes the string: a felt hammer meeting the moving string, solved live, so the tone brightens with the hammer's speed | Not started |
| [4.3](#43-touch) | Touch: MIDI velocity to hammer speed through an adjustable curve, and the soft-to-loud range calibrated | Not started |

## 4.1 Analysis for attacks

**What:** the analysis sees what happens in a note's first moments, which the hammer is all about.

**Includes:**
- **A constant-Q spectrogram:** the window shrinks as the frequency rises, so every partial is drawn as a line of even width in semitones and onsets are sharp in the treble. Today's spectrogram uses one 85 ms window for every frequency, which blurs every onset into a broad band ([1.1](milestone-1.md#11-audio-analysis-for-agents)). `npm run analyze` draws it, in place of the old one or beside it (decided while building).
- **Per-note attack measurements,** reported with each note:
  - **Rise time:** how long the note takes to reach its peak.
  - **Brightness over the attack:** how the balance of high and low partials changes over the first tens of milliseconds, e.g. the spectral centroid relative to the note's fundamental. This is what tells a hard strike from a soft one.
  - **The strike's noise:** the broadband energy at the onset that isn't in the partials. The engine makes none yet; it's measured now so milestone 6's knock can be checked against it.
- **Tested on synthetic sounds** with known attacks before it's trusted on renders, as in [1.1](milestone-1.md#11-audio-analysis-for-agents).

**Acceptance checks:**
- On synthetic tones with known envelopes and spectra, the rise time and brightness come out within a few percent, at the bottom, middle and top of the keyboard.
- The constant-Q spectrogram of a render shows each onset sharp in time and A0's low partials still apart.
- Every existing analysis test still passes, and the measurements of existing renders don't change.
- Today's piano, measured: its brightness doesn't change with velocity (the problem this milestone fixes), and its rise time follows `string.attackT60`.

## 4.2 The hammer strikes the string

**What:** each strike is a felt hammer flying into the string and bouncing off it, simulated live.

**Includes:**
- **The hammer:** a mass with a felt that pushes back harder the more it's squashed, as force = K x^p (x the compression, p from about 2 to 3.5 on real hammers; Hall and Askenfelt, and Russell's measurements). The hammer's mass, K and p are set along the keyboard, as the hammer's settings are today.
  - Stulov's hysteretic felt (it pushes back less as it recovers than as it's squashed) is a smaller refinement. It's added if the measurements show the plain power law misses something.
- **Solved live, against the moving string** (the owner's choice), as Bank, Zambon and Fontana's real-time modal piano does (IEEE TASLP 2010):
  - While the hammer touches the string, the force is worked out each sample from the hammer's position and the string's at the strike point, and pushes on each of the string's modes as the strike position's node pattern allows.
  - The hammer leaves when the felt is no longer squashed. In the treble it may bounce and strike again within the same blow, as real hammers can.
  - Re-striking a ringing string meets a moving string, so the result depends on what it was doing, as on a real piano.
  - The contact lasts a few milliseconds at most, so the extra work is brief. The rest of the time the string renders as it does now.
- **What it replaces:**
  - The partials' starting levels from a fixed contact time (step 2.1's formula). The contact time now comes out of the strike, shorter for a faster hammer.
  - `string.attackT60`'s glide toward the struck level: the strike shapes the attack itself.
  - Velocity as a plain volume scale: velocity becomes the hammer's speed (step 4.3 gives it its curve; until then a straight line over real hammers' range, about 1 to 6 m/s).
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

## 4.3 Touch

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
