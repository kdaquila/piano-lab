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
| [3.1](#31-inharmonic-partials) | Inharmonic partials: each string's partials follow the stiff-string law, with its stiffness set along the keyboard, and the analysis measures it | Not started |
| [3.2](#32-stretch-tuning) | Stretch tuning: each key tuned as an aural tuner would, by matching its octaves' partials, from the piano's own inharmonicity | Not started |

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
