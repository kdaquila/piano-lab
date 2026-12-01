# Milestone 2: Partials

**Goal:** a struck string with a real tone. Each string becomes many modes: its harmonic partials, with levels set by where the hammer strikes and how long the felt touches the string, and with the higher partials dying away faster than the fundamental, as on a real string. The sustain pedal arrives too, so the piano can be played legato and chords can ring.

**Done when:** each note has the partials a struck string would have, up to the **detail** setting and never above what the sample rate can carry; the levels follow the strike position and the hammer, and the decays follow the frequency, each measured by the analysis and checked by the sound-quality tests; the benchmark's baseline is stored again in the same PR, with the cost within budget; and the sustain pedal lifts the dampers, live and in files.

**What it won't sound like yet.** Partials are what make a piano tone instead of a pure sine. Several other things make it sound like a *piano*, and later milestones add them: real piano partials sit slightly sharp of the harmonic series (stiffness, milestone 3), the hammer brightens the tone as it's struck harder (milestone 4), and the two or three strings of a note beat against each other and die away in two stages (milestone 5). Until then, expect a clean struck-string tone, closer to a harp or an electric piano than to a grand.

## Steps

| Step | What | Status |
|---|---|---|
| [2.1](#21-harmonic-partials) | Harmonic partials: up to 64 modes per string, with levels from the strike position and the hammer's contact | Done ([#35](https://github.com/kdaquila/piano-lab/pull/35)) |
| [2.2](#22-partials-that-die-at-their-own-pace) | Partials that die at their own pace: higher partials decay faster, and the analysis measures each one's decay | Done ([#36](https://github.com/kdaquila/piano-lab/pull/36)) |
| [2.3](#23-the-sustain-pedal) | The sustain pedal: lifts every damper, live from MIDI, and from MIDI files and MusicXML | Done ([#37](https://github.com/kdaquila/piano-lab/pull/37)) |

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

**Decided while building it:**
- **The hammer is its own settings section, `[hammer]`:** `strikePositionLow`/`High` (a fraction of the string's length: 1/8 at A0, 1/16 at C8), `massLow`/`High` (grams: 11 and 3.5) and `stiffnessLow`/`High` (newtons per metre: 6,800 and 70,000), each spread from A0 to C8 on a log scale. The contact is pi sqrt(mass / stiffness): 4 ms at A0, 0.7 ms at C8, about 1.8 ms at middle C. The masses and contacts follow the KTH lectures on piano acoustics (Conklin, Askenfelt, Hall); the stiffnesses are what gives those contacts (K = m pi^2 / t^2). They're starting points for voicing: the stiffness is the brightness control.
- **Partial n starts at sin(n pi b) / (1 + (2 f t)^2):** the strike position's node pattern times the felt's low-pass, the smooth envelope of a half-sine pulse's spectrum (flat below 1 / (2 t), 12 dB an octave above). The pulse's own spectrum has sharp nulls, which would silence whole partials, the fundamental of some treble keys among them; a real contact isn't an exact half-sine, so the envelope is used. With the defaults the middle of the keyboard is fairly dark (middle C's corner is near its fundamental); stiffer felt brightens it.
- **A string peaks at its gain whatever its detail:** its partials are scaled together by the peak of one period of their sum, computed when the keyboard is built (to about 0.2%). A detail of 1 is exactly milestone 1's sine.
- **Hammer and detail changes are heard from the next strike, like gain.** They shape the strike, and changing a ringing partial's weight would make the waveform jump (a click). Each partial keeps the weight its last strike gave it; a partial that starts sounding at a strike starts from zero. A re-strike under new settings can still step slightly, as the new weights meet the old phases, but only at a strike.
- **`string.detail` is 64 by default.** A partial at or above the Nyquist frequency is left out, so at 48 kHz A4 has 54 partials and C8 5; all 88 strings together have 3,918.
- **The modes are single precision, in groups of four.** Each group's modes are turned together, so the CPU overlaps them instead of waiting on one mode's last step. Doubles in groups cost 20% of a core for 88 strings; single precision 15%, with pitch errors far under a thousandth of a cent, since the slow drift off the unit circle is put right every 64 samples. Real SIMD stays for later (*Runs on modest hardware*): MSVC's vectoriser wouldn't take the loop as standard C++, whether summing across modes or turning four samples of a mode at once.
- **The sound doesn't depend on how it's cut into blocks.** The modes are put back on the unit circle every 64 samples of the string's own count, not once a block, so a live render and an offline one match sample for sample, and releasing an undamped key still changes nothing at all.
- **What it costs:** all 88 strings ringing at full detail take 16% of one core (160 ms per second), one string 0.23%. Scaled to the ~230 strings of milestone 5, that's about 42%, inside the 50% budget before anything else is added. The benchmark's reference now does one mode's arithmetic per partial sounding, so its relative cost is per partial: more partials cost more time but not more relative cost. Doing each mode's work twice still fails it (+62%).
- **A keyboard's keys are on the heap.** With 64 modes a keyboard is about 120 KB, and debug builds kept several on the stack at once, which overflowed it; unisons will triple it. `KeyArray` holds the 88 keys, copied as a value. The audio thread never frees memory, so it sends the keyboards it has taken settings from back to the main thread (`spentKeyboards`), which frees them.
- **The everyday `dev` build is optimised, with debug info (RelWithDebInfo).** The debug build rendered about 25 times slower: 88 ringing strings needed four cores, and about 16 held notes overloaded one, so `npm start` would crackle. Memory errors are the `asan` build's job, as before. The C++ tests run in 8 s instead of 54.
- **What the tests check:** in C++, the partial count up to the detail and below the Nyquist frequency, the partials' frequencies and weights against the hammer's model, a struck string peaking at its gain at A0, A4 and C8 with 1, 8 and 64 partials, a detail of 1 being a pure sine, a ringing string keeping its sound exactly through hammer and detail changes until struck again, partials that start sounding starting from zero, block splits not changing the sound, and the hammer's spread, contact times, node pattern and 12 dB an octave roll-off. In Python, on real renders: harmonic partials at A0, A1, A4, C7 and C8 (with all 5 of C8's), each partial within 1 dB of the model down to 40 dB below the fundamental at A1, A4 and C7, A0's 8th and 16th partials missing while their neighbours sound, and a detail of 1 against 64 keeping the pitch, decay and peak.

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

**Decided while building it:**
- **Each partial decays at sigma = b1 + b3 omega^2,** the loss of Chaigne and Askenfelt's string equation (damping terms -2 b1 dy/dt and +2 b3 d3y/dt3; for a mode of frequency omega that works out to an amplitude decay rate of b1 + b3 omega^2). The equation was checked on Julius Smith's CCRMA pages on piano string modelling; the papers' own tables of b1 and b3 couldn't be fetched, so the default is a voicing starting point.
- **The fundamental keeps the string's own decay,** so `decayT60Low` and `decayT60High` still mean what they did, and each partial decays faster than the string's level by b3 (omega_n^2 - omega_1^2). **`string.partialLossT60`** sets b3, as the T60 that loss alone gives a partial at 10 kHz: 0.35 s by default, about the 20 per second measured for upper partials above 10 kHz. So a 2.6 kHz partial loses 1.3 per second on top of its string's decay: middle C's 10th partial dies in 2.9 s against its fundamental's 6.5 s. 1000 s turns it off.
- **Released, a damped partial dies at the damper's pace or its own, whichever is faster,** as the whole string did; an undamped partial keeps its own.
- **The decay is in each mode's turn:** each step also shrinks the mode's point, so a partial decays smoothly sample by sample at no extra cost. Every 64 samples the point is put back to the size its decay should have reached (computed from the decay over 64 samples), which also keeps rounding drift out. When a release or a settings change alters the decay between two of those boundaries, the next one takes the size as it is. A partial faded 120 dB below its string stops, before it reaches slow denormal numbers, and starts again from zero at the next strike.
- **A re-strike grows the faded partials back over about 5 ms,** like the attack (four 64-sample boundaries, `regrowthChunks`): the hammer brightens the note again, and jumping a faded partial straight back to full size would click. The benchmark is unchanged (+2%).
- **The analysis measures each partial's own T60** (`partial_level`: the spectrum at exactly its frequency, over windows long enough to keep its neighbours out), and `npm run analyze` reports it with each partial.
- **The sound-quality tests that measured the string's decay from the note's level now use its fundamental's T60,** since the note's level now falls faster than the string's as the high partials go. The damper, undamped-key and hammer tests turn the extra loss off (`partialLossT60 = 1000`), so they keep measuring only what they test.
- **What the tests check:** in C++, each partial's decay factor held and released against the model, a held partial's size after a second, the faded partials growing back smoothly after a re-strike (it fails if they jump back at once), and a faded partial stopping. In Python, on synthetic sounds, each partial's T60 to 2%, a quiet fast partial between two loud slow ones to 3%, and a steady partial having none; on real renders, every partial within 40 dB of the loudest at A1, A2 and A4 falling at the model's rate within 5%, the higher ones faster, and a re-strike restoring the high partials' levels.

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

**Decided while building it:**
- **The keyboard holds the dampers, not the key models.** `SustainPedal` joins the note events, and the keyboard keeps which keys are down and whether the pedal is: a key's damper falls only when its key is up and the pedal is up too. The models gained one function, `lift`, which takes the damper off a string without striking it.
- **The pedal going down lifts every damper,** so a string still dying under its damper rings on at its held pace from there, as on a real piano (pedalling just after a release catches the note's tail). Coming up, it lets the dampers fall on every key that isn't down.
- **The web UI can put the pedal down too, with one tap, and lift it with the next.** The on-screen keyboard is for trying things out, not for playing, so a toggle serves better than having to hold a button. It shows the piano's pedal, down from any source. The web API gained a `pedal` command and a `pedal` event (`down`); the clients share one pedal.
- **Several inputs share the one pedal:** it's down while any of them (a MIDI input, or the screen) holds it down, as a key held on two inputs is. An input that goes away lifts its pedal, as it lets go of its keys.
- **MusicXML:** `start` and `resume` put the pedal down, `stop` lifts it, and `change` lifts it and puts it down 0.1 s later (a zero-length lift would damp nothing); `continue` and `discontinue` only shape the printed line (checked against the MusicXML 4.0 reference). `<sound damper-pedal>` (yes, no, or a percentage, down from 50, as MIDI's 64) wins over a marking in the same direction.
- **At the same instant in a file, the pedal moves after the notes ending there and before the notes starting there,** so a pedal going down catches the new notes but not the old ones, as a pianist pedals.
- **What the tests check:** in C++, a key released under the pedal sounding until the pedal comes up, keys still down ringing on when it does, a re-strike under the pedal without a click, a string caught by the pedal after its release decaying at its held pace, the pedal's place at an instant, MIDI files' controller 64 (and the others still reported), MusicXML's markings and `<sound damper-pedal>`, live MIDI's threshold, the pedal shared between inputs and lifted when one goes, and the pipe's `pedal` command and event. In TypeScript, the pedal command and event through the web server (fuzzed with the other commands) and the UI's toggle. In Python, on real renders from a MusicXML score and a MIDI file, a key released under the pedal ringing at its held pace until the pedal comes up, then stopping at the damper's.
