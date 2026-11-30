# Milestone 2: Partials

**Goal:** a struck string with a real tone. Each string becomes many modes: its harmonic partials, with levels set by where the hammer strikes and how long the felt touches the string, and with the higher partials dying away faster than the fundamental, as on a real string. The sustain pedal arrives too, so the piano can be played legato and chords can ring.

**Done when:** each note has the partials a struck string would have, up to the **detail** setting and never above what the sample rate can carry; the levels follow the strike position and the hammer, and the decays follow the frequency, each measured by the analysis and checked by the sound-quality tests; the benchmark's baseline is stored again in the same PR, with the cost within budget; and the sustain pedal lifts the dampers, live and in files.

**What it won't sound like yet.** Partials are what make a piano tone instead of a pure sine. Several other things make it sound like a *piano*, and later milestones add them: real piano partials sit slightly sharp of the harmonic series (stiffness, milestone 3), the hammer brightens the tone as it's struck harder (milestone 4), and the two or three strings of a note beat against each other and die away in two stages (milestone 5). Until then, expect a clean struck-string tone, closer to a harp or an electric piano than to a grand.

## Steps

| Step | What | Status |
|---|---|---|
| [2.1](#21-harmonic-partials) | Harmonic partials: up to 64 modes per string, with levels from the strike position and the hammer's contact | Not started |
| [2.2](#22-partials-that-die-at-their-own-pace) | Partials that die at their own pace: higher partials decay faster, and the analysis measures each one's decay | Not started |
| [2.3](#23-the-sustain-pedal) | The sustain pedal: lifts every damper, live from MIDI, and from MIDI files and MusicXML | Not started |

## 2.1 Harmonic partials

**What:** each string sounds its harmonic partials, not just its fundamental.

**Includes:**
- **Modes at whole multiples of the fundamental** (milestone 3 makes them inharmonic), up to the **detail** setting, which rises from 1 to 64. Partials at or above the Nyquist frequency are left out, whatever the detail, so nothing aliases: C8 has only a few partials, A0 has all 64.
- **Partial levels from the physics of a strike:**
  - **Strike position:** a string struck at a fraction of its length can't sound the partials that have a node there, and those near them are weak (struck at 1/8, the 8th, 16th and 24th partials vanish). Set at the bottom and top of the keyboard and spread between them, as with decay.
  - **The hammer's contact:** felt that stays on the string for a time acts as a low-pass filter on the partials; the longer the contact, the darker the tone. Contact lasts a few milliseconds in the bass and well under one in the treble, mostly because bass hammers are heavier. The contact comes from the hammer's mass and its felt's stiffness, both physical settings that milestone 4 keeps when it makes the felt nonlinear (so that the tone brightens with velocity) and solves the strike sample by sample.
- **The same loudness as before:** a note's partials are scaled so the string's peak level matches `string.gain` at full velocity, so the keyboard stays balanced and a single key never clips.
- **Cost kept in hand:** the modes of a string are laid out so the compiler can run several at once (standard C++, no intrinsics). The benchmark's baseline is stored again in this PR, and the plan records the cost at full detail.

**Acceptance checks:**
- The analysis finds each note's partials at whole multiples of its fundamental, with nothing above the Nyquist frequency
- The partials' levels follow the strike position (the missing partials are missing) and the hammer's low-pass, within a few dB of the model's own prediction, at the bottom, middle and top of the keyboard
- A detail of 1 sounds as milestone 1 did; raising it adds partials and nothing else changes (pitch, decay of the fundamental, loudness within a dB)
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free re-strikes and settings changes
- All 88 strings ringing at full detail stay well inside the CPU budget (all ~230 strings with the pedal down under 50% of one core, once unisons arrive)
- Manual: you play it, and it sounds like a struck string rather than a sine

## 2.2 Partials that die at their own pace

**What:** a real string loses its high partials faster than its low ones, so a note darkens as it rings.

**Includes:**
- **Frequency-dependent decay:** each partial's decay rate is the string's own (as set in milestone 1, along the keyboard) plus a part that grows with the square of the partial's frequency, the loss model of Chaigne and Askenfelt and of Bank's modal piano. One setting says how much faster the high partials go.
- **The analysis measures each partial's decay** (T60 per partial, not just the note's), for agents and for the sound-quality tests.

**Acceptance checks:**
- Each partial's T60, measured by the analysis, matches the model within a few percent for the partials loud enough to measure
- A held note's spectrogram shows the high partials dying first
- The damper and the undamped top keys work as before
- Manual: a held bass note darkens as it rings, instead of only getting quieter

## 2.3 The sustain pedal

**What:** the right pedal: it lifts every damper, so released keys keep ringing until the pedal comes up.

**Includes:**
- **The pedal in the sound engine:** a pedal event joins the timed events. While the pedal is down, a released key's string rings on as if held; when the pedal comes up, every released string's damper falls. The undamped top keys are unaffected.
- **Live:** MIDI controller 64 (down at 64 and above), instead of being reported and skipped.
- **In files:** MIDI files' controller 64, and MusicXML pedal markings, so `piano-lab render` plays them. A `Performance` gains pedal events.
- **The web UI and the web API show the pedal's state,** as they show held keys.

**Acceptance checks:**
- A key released with the pedal down rings at its held decay, and stops at the damper's pace when the pedal comes up; a re-strike under the pedal still works without a click
- A MIDI file and a MusicXML score with pedal markings render with the pedal, measured by the analysis
- Live MIDI with a real pedal works, and the web UI shows it, on the laptop and on a paired phone
- The other pedals (sostenuto, soft) are still reported once and skipped
- Manual: you play legato with the pedal, and chords ring on
