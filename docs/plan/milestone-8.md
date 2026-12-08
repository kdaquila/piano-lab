# Milestone 8: The piano's body

**Goal:** the board heard as a whole piano throws it: round the rim and off the lid, differently in each direction. Since 6.5 the board has been heard from the player's seat with nothing round it, and since 7.4 its underside reaches the ears by one shortest way round a rim of a set depth. The body is part of the instrument's character, so it belongs to the piano; the room it plays in is milestone 10's.

**Done when:**
- The underside's sound round the rim is measured against the whole edge, and the better of the two is kept (8.1: the shortest way stays; the A4 notch waits for the slow reference model).
- A grand's lid can be closed or open on its stick, and the open lid reflects the top face's sound as a real lid does, measured against the binaural head at the pianist's seat.
- How strongly the piano radiates in each direction, at each frequency, is worked out from the same board, rim and lid, and drawn, ready for the room (milestone 10) to be fed by it (8.3: `piano-lab directivity`, drawn by `npm run directivity`).
- Everything ringing still fits in half the time budget, and nothing here costs more while playing: the body only changes the gains worked out when the board is solved or the body changes.

**What it won't sound like yet.** The room (milestone 10): the piano is still heard dry, as in an anechoic room, with only what the board, the rim and the lid send to the ears.

## Steps

| Step | What | Status |
|---|---|---|
| [8.1](#81-the-rim) | The rim: the whole edge tried against the shortest way, and the built-in piano refitted after 6.6 | Done |
| [8.2](#82-the-lid) | The lid: off, or open on its short or full stick, reflecting the board's sound | Done |
| [8.3](#83-where-the-sound-goes) | Where the sound goes: the piano's radiation in every direction, drawn, for the room | Done |

**Decided before building it** (each Claude's call during the unattended run, for the owner's review):
- **Measured against what we have.** No open recording measures a grand piano's directivity: the TU Berlin database of instrument directivities (Ackermann, Brinkmann and Weinzierl, 2023, arXiv 2307.02110) has no piano, and studies of grand pianos measure the soundboard, not the lid open and closed. So the rim and the lid are judged against the references milestone 7 already uses (the A4 notch and the levels against middle C, against the close references; the lean, against the binaural head at the seat), and the directivity against what the literature says of it in words: the treble leaves the board most strongly straight up, so the open lid throws it towards the open side, while the bass goes round everything (US patent 4,211,142, "Sound reflector for grand pianos"; room-acoustics lecture notes, arXiv 2111.01900).
- **The body changes how the board is heard, never how it rings.** Like 7.4's rim depth, the rim's paths and the lid change only the gains from the board's modes and patches to the ears, worked out again when the body changes, and fade in as 6.5's do. So none of it costs anything while playing.
- **Only grands have a lid here.** An upright's board stands behind its case's back, facing the wall; its top lid is small and over the action, not the board. Until the room brings walls (milestone 10), an upright's board is heard round the rim as 7.4 left it.

## 8.1 The rim

**What:** the board's underside heard round the whole rim, as a real edge sends it.

**Includes:**
- **Every point of the edge, not the shortest:** 7.4 takes each patch's underside round one point of the board's edge, the nearest, so the two faces interfere sharply at the pitches where that one path's delay puts them in antiphase. A real edge diffracts along its whole length, over paths whose delays spread, which fills such notches in. Here each patch's underside reaches each ear over the whole edge, each piece of it weighted as the edge diffracts it.
- **The rim's outline from the board's:** the rim follows the board's edge, as the board's mesh already gives it, at `soundboard.rimDepth` below it.

**Acceptance checks:**
- A4's level against middle C, its partials' balance and its early brightness land within the references' spread (the 7.6 review's second gap), or the gaps left are written up with what's still missing.
- The stereo picture still has the bass to the left and the treble to the right against the binaural head.
- The cost while playing is unchanged; the time to rebuild the body when a setting changes is measured and stays short enough to feel live.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **The shortest way round stays; the whole edge was tried and measured worse.** Each patch's underside was sent on by every piece of the edge, weighted one over its distance from the patch times its distance from the ear, as an edge's secondary sources spread (Svensson, Fred and Vanderkooy, JASA 106(5), 1999), the weights summing to one and gathered into 8 groups by path length. It filled in A4's notch (A4 at mf from 8.9 to 5.4 dB under middle C, the references 0.5 to 1 dB over) but cancelled less of the bass, leaving A1 and A2 2 to 3 dB too loud against middle C. Scored by the fit (lower is closer to the references), from the built-in piano: the shortest way 233.3 (120 measurements outside the spread), the whole edge 254.5 (128); a second version that kept the shortest way's level in the bass, 264.3 on the grid. Each refitted with every tone setting free: the shortest way 224.4 (118), the whole edge 235.7 (121). Changing the rim's depth didn't rescue it (a 5 by 5 grid of depth and the board's loss factor, best 255.8). So the whole edge isn't kept.
- **What the shortest way leaves:** its score jumps with the rim's depth (233 at 240 mm, 279 at 200, 297 at 280), as its notches move across the compared notes; the whole edge's moves smoothly. So the built-in rim sits where the notches happen to fall well, and a rim of another depth may sound worse than the physics warrants. The underside's way round a real rim (down inside it, out past its bottom edge and back up outside) is a radiation problem the slow reference model after the MVP can solve properly, with a boundary-element model of the board in its case; the A4 notch waits for it.
- **The built-in piano refitted after 6.6.** Sympathy changed how the strings decay, so the fit was run again (`npm run fit`, 600 renders), from the 7.5 values: the hammers a little lighter in the bass (10.7 g at A0, was 11.1) and heavier in the middle and treble (9.7 g at middle C, was 9.5), striking a little nearer the string's end in the bass, the felt 3 to 4% softer from A2 to A5, and the rim 241.25 mm (was 240). The score falls from 233.3 to 224.4: four reference gaps close (A1, A3, A5 and middle C, each one partial's balance at mf) and two open (A3's late brightness and middle C's 2nd partial at mf).

## 8.2 The lid

**What:** a grand's lid, closed or open on its stick.

**Includes:**
- **The lid as a reflector:** a rigid plate the shape of the rim's top, hinged along the straight side, held open at a fixed angle by its stick. It reflects the top face's sound wherever it's large against the wavelength, and lets the bass, much longer than it is wide, go round it.
- **Closed:** the lid lies on the rim, and the top face's sound reaches the ears through it and round it, much reduced in the treble.
- **A setting for it:** closed, the short stick or the full stick. The built-in piano is open on the full stick, as concert grands are usually played (how the references' lids were set isn't published). The angles come from a real grand's stick lengths and where they meet the lid, measured from sources when it's built.

**Acceptance checks:**
- With the lid open, the levels and the lean at the seat stay within the binaural head's spread, or move towards it; the 7.6 review's fifth gap (the lean) is rechecked.
- Closing the lid makes the treble quieter at the seat, measured, and the bass about as loud.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **The lid is open or off; a closed lid isn't modelled.** Closed, the board's top face sounds into the space under the lid and out at its edges: a cavity, not a reflector, which needs more than the board's gains to its two ears. So `soundboard.lid` is 0 (off, as before), 1 (the short stick) or 2 (the full stick).
- **The sticks hold it at about 7 and 35 degrees,** as Decca's recording guide gives them ("Classical Recording: A Practical Guide in the Decca Tradition", Routledge, ch. 5); Sound on Sound's 10 and 38 were quoted second-hand. The lid hinges along the spine 0.2 m above the board: our estimate from a grand's case (about 1 m to the closed lid's top, the keys about 0.72 m up), as no source gives the board's height in the case.
- **A mirror image, faded at the lid's edges.** Each patch of the board is heard a second time, from its mirror image in the lid's plane, where that way meets the lid; how much of it comes back is a knife-edge's Fresnel integral at the lid's nearest edge (half at the edge, whole a few Fresnel zones in, fading beyond), so the long waves pass the lid by. The board's modes add it with its delay; above them, where the board is statistical, it adds power. The lid doesn't shade the direct way: from the bench the ears are under the lid's plane, as the board is.
- **Built in: the full stick, though it doesn't match the references better.** With it, 120 measurements fall outside the references' spread, against 118 with no lid: A4 comes up against middle C (pp from 13.3 to 9.3 dB under it, now inside the spread) and middle C's 2nd partial at mf and ff comes inside; but A1 and A2 come up about 2 dB against middle C, and middle C and A4 lean 2 to 2.5 dB further left, away from the binaural head (C4 at mf 7.1 dB, the head 0.2). No reference tells a lid open from closed or off, and the binaural head's own lid isn't published, so the measurements can't settle it; a grand is played with its lid up, which is the physical default (the owner's rule: real-piano defaults, every setting free). The lean is the 7.6 review's fifth gap, now wider in the middle.

## 8.3 Where the sound goes

**What:** the piano's radiation in every direction, at each frequency, from the same board, rim and lid.

**Includes:**
- **Directivity, worked out and drawn:** how strongly the piano sends each band of frequencies in each direction round it, at a distance, with the lid off and open (a closed lid isn't modelled, 8.2). Drawn by the analysis (see below).
- **The total power it sends out:** per band, which the room (milestone 10) needs to know how much of the piano it fills with, and from which side.

**Acceptance checks:**
- With the lid open, the treble goes most strongly up and out towards the open side, and the bass about equally everywhere, as the literature describes; taking the lid off takes the treble's lobe away.
- The radiated power, summed over every direction, agrees with the board's radiation worked out apart, with no lid (the same energy two ways).

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **The same ways as the ears, 20 m out.** `models::directivityOf` sends each patch of the board to a far point by the ways `makeBoardSound` and `heardDirectly` use for the ears: the face toward the point straight to it, the other face round the rim in opposite phase, and the top face again off the open lid, with its knife-edge Fresnel factor. The straight way up is shaded where it crosses the lid, by the same factor from the shadow's side; a way off the lid going down past the board's plane is stopped where it crosses inside the case's outline. Below the board's highest solved mode each mode rings alone at 1 m/s and the band's modes add as powers; above it each patch rings alone, its ways adding as powers, the top face reaching only above the board and off the lid, the underside only below (6.5's statistical board). Octave bands from 63 Hz to 8 kHz, every 10 degrees round and in ten bands of 18 degrees up and down, which tile the sphere with none in the board's plane, where its faces' ways part.
- **Its power is per unit of motion, not what a note plays.** Each band's power is for every mode (or every patch, above the modes) at 1 m/s, so it compares directions and lids, not bands: the modal and the statistical bands aren't on one scale. The room (milestone 10) will weigh it by what is actually ringing.
- **Drawn by the analysis, not the web UI.** `npm run directivity` works it out with the lid off and on the full stick and draws each band from above and from the player (`analysis/pianolab_analysis/directivity.py`), as `npm run analyze` draws a render's spectrogram: it's a measurement for agents and the owner, and the web UI gains nothing to play with from it until the room uses it. It takes a few seconds, its directions shared among the machine's threads, so it isn't worked out live.
- **What it shows** (the built-in piano): with the lid on the full stick, the 4 and 8 kHz bands are 7.6 dB weaker near straight up (81 degrees) than with no lid, and 1.7 to 2.3 dB stronger out to the treble side than back to the spine, within 27 degrees of the board's plane (the lid at 35 degrees sends what rises straight up out at 20 below the horizontal). The power stays within 0.4 dB of the lidless board's in every band (the lid moves it, it doesn't make or lose it, but for what the case stops). Without the lid the board sends exactly as much up as down, and above its modes the far field summed over the sphere is the baffled patches' power worked out apart, within 0.2 dB.
- **A limit: the lid at 63 Hz.** The lid adds a lobe at 63 Hz, low out to the treble side, so with it the bass spreads over 6.8 dB round the piano, within about 4 dB of its average. There the lid is about half a wavelength long, where a knife edge's Fresnel factor is only a rough guide; the bass going round the lid would be better worked out by the reference model's boundary elements (milestone 7's slow reference lane). It changes no render: the ears are above the board and in front of the lid.
