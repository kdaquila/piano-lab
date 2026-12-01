# Milestone 3: Stiffness

**Goal:** strings that are stiff, as real piano wire is. A stiff string's partials sit sharp of whole multiples of its fundamental, more so the higher they are, and more so toward the top and bottom of the keyboard. That inharmonicity is a large part of what makes a piano sound like a piano and not a harp. It's also why pianos are tuned with stretched octaves, so this milestone tunes the piano the way an aural tuner would.

**Done when:**
- Each string's partials follow the stiff-string law, set along the keyboard by a model of real pianos' strings, measured by the analysis and checked by the sound-quality tests.
- The piano is stretch-tuned from its own inharmonicity, so its octaves' partials line up. Strict equal temperament stays available.
- The benchmark stays within budget.

**What it won't sound like yet.** The tone gains a piano's slightly metallic shimmer, and octaves and chords sound like a tuned piano. Later milestones still have to add these:
- The hammer brightening the tone as it's struck harder (milestone 4).
- The two or three strings of a note beating against each other and dying away in two stages (milestone 5).
- The soundboard's body and the sympathetic ringing of other strings (milestone 6).

## Steps

| Step | What | Status |
|---|---|---|
| [3.1](#31-inharmonic-partials) | Inharmonic partials: each string's partials follow the stiff-string law, with its stiffness set along the keyboard, and the analysis measures it | Done ([#39](https://github.com/kdaquila/piano-lab/pull/39)) |
| [3.2](#32-stretch-tuning) | Stretch tuning: each key tuned as an aural tuner would, by matching its octaves' partials, from the piano's own inharmonicity | Done ([#40](https://github.com/kdaquila/piano-lab/pull/40)) |

## 3.1 Inharmonic partials

**What:** each string's partials sit where a stiff string's do, not at whole multiples of its fundamental.

**Includes:**
- **The stiff-string law:** partial n of a string pinned at both ends sounds at n f0 sqrt(1 + B n^2). f0 is the fundamental an ideal, perfectly flexible string would have, and B is the string's inharmonicity coefficient. B grows with the wire's stiffness and diameter, and falls with its tension and length (B = pi^3 E d^4 / (64 T L^2) for a plain wire).
  - **The key's pitch stays its first partial,** so tuning still means what it did, and every higher partial moves up from there.
  - **What depends on a partial's frequency follows its real one:** the hammer's low-pass, the loss that grows with frequency (step 2.2), and the cut at the Nyquist frequency. A top key may lose a partial it had.
  - **The strike position's node pattern is unchanged,** since a pinned stiff string's mode shapes are still sines. To be checked against a source while building.
- **B along the keyboard from real pianos' strings,** using the two-bridge model of Rigaud, David and Daudet (JASA 2013):
  - log B follows a straight line on each bridge, and B is the sum of the two lines.
  - The treble bridge's line is much the same on every piano, since treble strings are standardised (their fit: B about 3e-4 at middle C, rising to about 0.03 at C8).
  - The bass bridge's line is each piano's own: wound strings make B rise again toward A0. Its slope and level become settings, the voicing controls for how "clangy" the bass is.
  - A scale on the whole curve allows a less or more inharmonic piano, from a pure harmonic string (0) up.
- **The analysis measures each note's B:** from its partials' frequencies, fitted to the stiff-string law, reported with the note. Note naming keeps working on inharmonic notes, since the partials no longer sit on a harmonic series.
- **Cost kept in hand:** only the partials' frequencies change, once, when the keyboard is built, so the benchmark should barely move. It's checked anyway.

**Acceptance checks:**
- The analysis finds each partial where the stiff-string law puts it, for the model's B, at the bottom, middle and top of the keyboard. Each note's measured B matches the model's, to a few percent where there are enough partials.
- The first partial is still the key's pitch, and A4 is still 440 Hz.
- An inharmonicity scale of 0 sounds exactly as milestone 2 did (harmonic partials), and nothing but the partials' frequencies changes with it.
- The analysis still names every key A0 to C8 correctly.
- Partials at or above the Nyquist frequency are still left out, using their real frequencies.
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free re-strikes and settings changes (a change of B bends the partials of a ringing note, as a tuning change bends its pitch).
- Manual: you play it, and it sounds more like a piano, with a brighter, slightly metallic bass and a bell-like top.

**Decided while building it:**
- **The default is a concert grand** (the owner's choice; the short grand cabinet only saves living-room space). Its bass uses Rigaud et al.'s typical values (sB = -8.9e-2, yB = -7), which are a large grand's: B is 1.5e-4 at A0, falls to its least, 7e-5, around C2, and rises along the treble line to 3.1e-4 at middle C, 7.1e-4 at A4 and 0.026 at C8. No published per-note B of a concert grand could be read, so this is a starting point, not a measurement of one. The paper's text lost sB's minus sign. It must be negative, as B rises toward A0, and with a positive sB C8 would be about 1000 times too stiff.
- **The settings** (in `[string]`): `inharmonicity` scales the whole curve (1 is the concert grand, 0 harmonic, up to 4; step 3.2 narrowed it from 10 for its slider). `bassInharmonicityA0` (1.4e-4) and `bassInharmonicityFall` (2.9 times less each octave up) are the bass bridge's line, put as B at A0 and a fall per octave rather than the paper's log-scale slope and intercept. The treble bridge's line is fixed at Rigaud et al.'s fit, as planned.
- **Checked against sources:** the partial law and its sine mode shapes for a string pinned at both ends (Fletcher, JASA 1964): with pinned ends the stiffness term doesn't mix the modes, so the strike position silences the same partials. Real ends are a little stiffer than pinned, which bends the shapes only near the ends, far from the hammer.
- **A string's level is still set by the peak its partials make in step,** as a strike starts them. A stiff string's partials then drift out of step, so its waveform never quite repeats and its peak wanders: up to about a third above `string.gain` at the top, where few partials are far from whole multiples. Its loudness (RMS) stays within a few percent of a harmonic string's. Scaling the level to the drifting peak instead would make a key's loudness depend on its stiffness.
- **Fewer partials fit below the Nyquist frequency:** A4 now has 38 where it had 54, and C8 has 4 (its 5th would be at 26.6 kHz). The hammer's low-pass also takes more off the sharpened upper partials, so a stiff A4 reports about 10 partials within 60 dB where a harmonic one reported more.
- **The analysis finds a note's overtones by the stiff-string law:** for its lowest partial, it tries B from 0 and from 1e-6 to 0.1 in 2% steps, takes the one that puts the most partials within 1% of the law, then fits B to them by least squares ((f_n / n)^2 is a straight line in n^2), keeping the last fit that at least two overtones agree on. The overtones it claims for the note are then those within 3% of the law for that B, as before for harmonic notes, so short notes measured over a few tens of milliseconds aren't split. The fitted B is reported with each pitch (`inharmonicity` in the JSON), or null with fewer than two overtones (G7 and up). On renders, every key's B matches the model: A0 within 5%, A4 and C7 within 3%.
- **What the tests check:** in C++, B along the keyboard (middle C, C8, the bass rise and its least, the scale and the bass settings), the partials' frequencies, levels and decay at their real frequencies, the count below the Nyquist frequency, the first partial staying the key's pitch, harmonic strings at inharmonicity 0, a stiff string's loudness and peak, and a ringing key bending to new stiffness without a click. In Python, on synthetic sounds, B measured to 2% at A0, middle C and C7, a stiff chord named as its notes, and a harmonic tone measuring none. On real renders, every partial where the law puts it at A0, A1, A4, C7 and C8, each note's B, harmonic strings at 0, all 88 keys named correctly in one run, and the hammer, node and decay tests at the partials' real frequencies.
- **Found but not changed:** in a fast run up the top of the keyboard, an undamped key still ringing loudly is named again with the next key (G6 with G#6 and A6). It happens with harmonic strings too, so it isn't from this step. The all-keys test damps every key.

## 3.2 Stretch tuning

**What:** the piano tuned the way an aural tuner tunes a real one. Octaves are widened until their partials line up, instead of every fundamental sitting at strict equal temperament.

**Includes:**
- **Octave tuning from the piano's own inharmonicity:** starting from A4 at the tuning pitch (`tuning.a4Hz`), each octave is tuned so a chosen pair of partials meets.
  - The pair is partial 2r of the lower note and partial r of the upper one: a 2:1, 4:2 or 6:3 octave, or a mix of two.
  - The octave type follows Rigaud et al.'s model. It's wide in the bass (where the ear hears pitch in the third to fifth partials) and narrows to 2:1 at the top (where it hears the first).
  - The keys between the octaves are filled in smoothly, as a tuner sets the temperament octave first and tunes from it.
  - The result is the familiar Railsback curve: within about 5 cents of equal temperament in the middle of the keyboard, and down to about 30 cents flat at the bottom and 30 cents sharp at the top, depending on the strings.
- **Settings:** how wide the octaves are (the octave type), and a choice of strict equal temperament instead, for comparison. Changes apply live, as `tuning.a4Hz` does: a ringing note bends to its new pitch.
- **It follows the strings:** change the inharmonicity settings and the tuning follows, as a tuner would retune a different piano.
- **The analysis reports each note's deviation from equal temperament** in cents, so the tuning curve can be plotted and checked.

**Acceptance checks:**
- Rendered octaves across the keyboard have the chosen partials matching within a few cents (beating slower than about one beat per second), where equal temperament makes them beat.
- A4 stays at `tuning.a4Hz`. The deviation from equal temperament rises smoothly from the middle toward both ends, within the range measured on real pianos.
- Strict equal temperament puts every first partial at its equal-tempered pitch, as before.
- The tuning follows a change of the inharmonicity settings, and a harmonic piano (inharmonicity scale 0) is tuned to strict equal temperament.
- Manual: octaves and chords sound like a freshly tuned piano. Comparing with strict equal temperament, the stretched tuning's octaves sound cleaner.

**Decided while building it:**
- **Tuned as a tuner tunes, not by the paper's interpolation.** Rigaud et al. tune the A's by octaves from A4 and fit a polynomial through them for the other keys, which can wobble past the last A (C8 is beyond A7). Here the temperament octave A3-A4 is set first, A3 an octave below A4 by the model and the keys between dividing it evenly, and every other key is tuned by an octave from those. So every octave outside the temperament octave lines up exactly the partials its octave type chooses, C8's included. The model works in cents from equal temperament, so it doesn't depend on `tuning.a4Hz`.
- **The octave type** follows the paper: rho(m) = (kappa / 2)(1 - erf((m - 60) / 25)) + 1, for the octave whose lower note is m. **`tuning.bassOctave`** is its bass value, kappa + 1: 4.5 by default (their kappa = 3.5), so about 6:3 at A3-A4 and nearly 2:1 at the top. m0 = 60 and alpha = 25 are fixed at the paper's values.
- **The built-in curve** (concert grand strings): -16 cents at A0, -7 at A1, -2 around middle C, 0 at A4, +4 at A5, +11 at A6, +29 at A7 and +37 at C8. That's gentler in the bass than the -30 cents of smaller pianos, as a concert grand's long bass strings are less stiff.
- **`tuning.stretch`** scales the stretch: 0 is strict equal temperament, 1 the tuned piano, up to 2. A scale rather than a switch, so the slider can go between and past. Harmonic strings (`string.inharmonicity = 0`) need no stretch, so they're tuned to equal temperament whatever it says.
- **Two sliders on the main screen** (the owner's choice), beside volume and release, for comparing by ear while playing: **Stretch tuning** ("Equal temperament" at 0, then a percentage) and **String stiffness** (`string.inharmonicity`, "Harmonic" at 0). For the slider, `string.inharmonicity` now runs 0 to 4, not 0 to 10. While the strings are harmonic, the Stretch tuning slider is disabled and says it has no effect (the owner found it silently doing nothing while trying it).
- **The analysis needed no change:** each pitch's cents were already its distance from equal temperament at A4 = 440 Hz.
- **What the tests check:** in C++, the octave type along the keyboard, A4 at the tuning pitch, every octave's chosen partials meeting exactly, the temperament octave divided evenly, the curve rising all the way within the real range, stretch 0 and harmonic strings at equal temperament, the stretch scaling the curve, the tuning following the strings and the octave type, the keyboard playing the stretched pitches, and the settings' ranges. In Python, on renders, A0, A1, middle C, A4, C7 and C8 at their stretched pitches to 0.1 cent, A0, A4 and C8 at equal temperament with the stretch off or harmonic strings, and two octaves played note by note: A3-A4's 6th and 3rd partials within 0.3 Hz (over 1 Hz apart in equal temperament), and C7-C8's 2nd and 1st beating less than a fifth as fast as in equal temperament.
- **The all-keys naming test now holds each key until the next is struck:** with the stretched pitches, E2's release on its own was heard as an onset (an older quirk of the onset finder with bass releases, not of the tuning).
