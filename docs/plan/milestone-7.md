# Milestone 7: Real pianos as the reference

**Goal:** a piano that sounds like a piano, not only one built like a piano. Through milestones 2 to 6 the model gained a piano's physics part by part, each derived from how the instrument is built, and the owner expected the sound to land close to a real piano with voicing left only for taste. It didn't. Ever since the first partials (milestone 2), notes ring with a brassy, synthesizer-like "waah" where a piano says "duh". Measured against a real Steinway B (step 6.5's check-in), the middle register's fundamental is weak under loud 2nd to 5th partials, the bass is too dark, and the high partials die three to eight times too fast.

So this milestone takes real recordings as the reference. The engine keeps defining a physical parameter space, and the recordings show where in it a real piano sits. Each mismatch that no physical setting can close points at physics that's missing. The recordings are **measured, never played**, and the output is never filtered to match them. The aim is a realistic regime, not a copy of one particular piano.

**Done when:**
- Open recordings of real pianos are fetched into a local cache by one command, never committed, and a second command renders the same notes on our piano and measures both the same way: partial levels over time, decay per partial, brightness, the attack, the stereo picture.
- The sound-quality tests take their expectations from the references: a note passes when it lands within the spread between real pianos (with a margin), not near a number picked by hand.
- The hammer's felt is hysteretic, as real felt is, and the high partials lose energy at rates measured on real pianos.
- The board radiates from both faces, so the bass's fundamentals are as weak, against their upper partials, as on a real grand.
- The built-in piano's physical settings are fitted to the references within physical ranges, and what still disagrees is written up as clues to missing physics.
- Everything ringing still fits in half the time budget.

**What it won't sound like yet.** The piano should sound like a real one heard close up, dry. Later milestones still have to add this:
- Sympathy between the strings (6.6, which follows this milestone).
- The rim and the lid, and how the piano throws its sound around (milestone 8).
- The room (milestone 9).

## Steps

| Step | What | Status |
|---|---|---|
| [7.1](#71-references-and-comparison) | References and comparison: fetch real recordings, measure ours against them, and the sound tests built on them | Done |
| [7.2](#72-hysteretic-felt) | Hysteretic felt: the hammer's felt pushes harder as it's squashed than as it recovers | Done |
| [7.3](#73-where-the-high-partials-lose-their-energy) | Where the high partials lose their energy: each partial's losses taken apart and measured against real pianos | Done |
| [7.4](#74-the-board-radiates-from-both-faces) | The board radiates from both faces: its top and its underside, which cancel in the bass, round the rim | Done |
| [7.5](#75-fitting-the-built-in-piano) | Fitting the built-in piano: its physical settings fitted to the references within physical ranges | Not started |
| [7.6](#76-what-still-disagrees) | What still disagrees: the mismatches no setting closes, as clues to missing physics | Not started |

**Decided before building it** (for the whole milestone):
- **Recordings are the reference, measured, never played** (the owner's choice). A piano has too many parameters to land on a realistic sound from first principles alone: felt, damping and radiation are values only a real instrument can tell. So the model's physical settings are fitted to recordings, and a mismatch no setting closes is a sign of physics that's missing. The output is never filtered or equalised toward a recording, which would hide that sign and break [derive, don't add knobs](../vision.md#the-pianos-settings-describe-the-piano-derive-the-rest).
- **Before the slow reference model.** An offline finite-element model (after the MVP) would answer "is our shortcut accurate?" but not "are our inputs real?": it shares the engine's unknown felt, damping and radiation. Recordings answer the second, which is the one that's been wrong.
- **The references** (licences checked 2026-12-07), kept in a local cache outside the repository, like the online pictures:
  - **University of Iowa MIS piano:** a Steinway B, every key at pp, mf and ff, two microphones 8 inches above the strings in a small studio. Free to use "without restrictions".
  - **bitKlavier Grand (Princeton):** a new Steinway D, 16 velocity layers at every minor third, from nine microphone pairs. Two are used: the Piano Bar inside the piano (close, no room) and a binaural dummy head at the pianist's seat, which is what 6.5's two ears are meant to hear. CC BY 4.0. Its samples were denoised and have 5 ms fade-ins, so their first 5 ms aren't measured.
  - **Felt parameters:** Chabassier and Duruflé, "Physical parameters for piano modeling" (INRIA RT-425, 2012), per-key hammer mass, felt stiffness, exponent and losses; and Stulov's hysteretic felt (JASA 97(4), 1995; Stulov and Kartofelev, 2009).
- **Close and dry first.** The references closest to the strings (Iowa, the Piano Bar) judge the tone; the binaural head judges the stereo picture. Rooms and lids differ between recordings, so they're compared after the body (milestone 8), never fitted into the strings.
- **Built during the owner's unattended run** (2026-12-07): the owner set the goals and the order; decisions taken while building are Claude's, marked as such below for the owner's review, and each by-ear check is replaced by a measurement against the references, with a [listening list](listening-list.md) for the owner at the end of the run.

## 7.1 References and comparison

**What:** real recordings, fetched and measured, and our piano measured beside them.

**Includes:**
- **`npm run references`** fetches the reference recordings into a cache next to the repository (the notes and velocity layers the comparison uses, not whole libraries), and checks them.
- **`npm run compare`** renders the same notes on our piano, at velocities matched to each reference's loudness, and measures both with the analysis: each partial's level over time, each partial's decay, brightness over time, the attack, and for the binaural reference the stereo picture. It writes a report per note and a summary of where ours falls outside the references.
- **The sound-quality tests on the references:** the tests whose expectations were numbers picked by hand (42 of them fail against 6.5's piano) take their ranges from the references instead. A note passes when it lands within the spread between the real pianos, widened by a margin. Tests of things the references can't tell (silence, determinism, the pedal) stay as they are.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **What's fetched:** every minor third from A0 to C8 (where bitKlavier has samples), from Iowa at pp, mf and ff, and from the Piano Bar at layers 4, 8 and 14 of 16 as pp, mf and ff; the binaural head for the compared notes at mf and ff. About 0.95 GB, in `piano-lab-references` beside the repository, so every worktree shares one. Iowa didn't publish A0 at pp or mf.
- **Loudness matched by velocity, levels compared as differences.** Ours plays each loudness at the middle of bitKlavier's layer (MIDI 28, 60 and 108). A recording's absolute level is its microphones', so only differences are compared: each partial against the fundamental, brightness against the fundamental, decay rates, and the lean between the ears.
- **The measurements:** each partial's balance against the fundamental (partials 2 to 6, 50 to 350 ms); brightness, the spectral centroid over the fundamental, early (20 to 120 ms) and a second on; each partial's decay over its first second (partials 1 to 8); and the lean, against the binaural head only. The attack's rise is left out: bitKlavier's samples fade in over 5 ms, and the knock is measured on ours already. Details in [rendering.md](../rendering.md#against-real-pianos).
- **The range:** the two Steinways' values, widened by 3 dB (levels, the lean), a factor of 1.2 (brightness) and 30% (decay rates, at least 1 dB/s). Two pianos make a narrow spread in places and a wide one in others (Iowa's A2 has its second partial 10 dB over its fundamental, the D's 6 dB under); more references would firm it up.
- **The known gaps are a list the tests keep true.** The measurements ours misses are listed in `analysis/tests/reference_gaps.txt`. Each is expected to fail, and once it passes it fails until it's taken off the list. So the gate passes while the gaps are open, and the list always says what's left.
- **6.5's 26 hand-picked tests stay marked as expected failures.** The partials' balance, decay and brightness they checked are judged against the references now; the rest (glide, phantoms, the two stages of a unison, B's fit) the references can't tell apart from the strings' own physics, so they wait for 7.5's fit and 7.6's review.

**Acceptance checks:**
- One command fetches the references from scratch; a second run fetches nothing. *Done: 190 recordings; a second run fetches nothing.*
- The comparison report covers at least A1, A2, A3, C4, A4, A5 and A6 at two loudnesses, against both Steinways. *Done: at three loudnesses, 278 measurements.*
- The sound-quality tests pass where ours lands within the references' spread, and those that fail name the measurement and the reference, so they read as the work list for 7.2 to 7.5. *Done: 136 pass, 142 are known gaps, each reporting ours, both Steinways and the range. The gaps' pattern: in 47 of 54 balance gaps the upper partials are too loud against the fundamental (middle C's 3rd to 6th by about 20 dB), brightness too high early (C4 four times its fundamental, the Steinways 1.2 to 1.9), and in 58 of 68 decay gaps ours dies faster, most of all the 5th partial up. The first two point at the felt (7.2), the third at the high partials' losses (7.3).*

## 7.2 Hysteretic felt

**What:** the hammer's felt, as real felt behaves.

**Includes:**
- **Stulov's hysteretic felt:** the felt's force is its spring force less a fading memory of how it was squashed, so it pushes harder going in than coming out and rounds off the strike's force. The pure spring of 4.4 has no such losses, so its force pulse is too sharp, which overfeeds the 2nd to 5th partials.
- **Hammer settings from measured hammers:** the per-key mass, stiffness, exponent and losses start from Chabassier and Duruflé's report, as the piano's presets describe their hammers. The built-in hammer mass at middle C is 2.97 g; theirs is about 8.7 g.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **Stulov's felt in its short-memory form:** F = K (x^p + tau d(x^p)/dt), never pulling. Stulov's full law fades its memory over a relaxation time of microseconds, far shorter than a contact of milliseconds, so it reduces to this, as Chabassier and Duruflé use it. It adds one setting, `hammer.feltLoss` (tau, in seconds), a curve like the others.
- **The built-in hammers are Chabassier and Duruflé's Steinway D hammers,** all four curves from their formulas: mass 11.1 g at A0 to 5.7 g at C8 (8.7 g at middle C), stiffness rising by the same ratio each key from 5.0e7 to 2.1e12, the exponent from 2.28 to 3.54, and the loss from 4.6 ms at A0 to 0.73 µs at C8. Their printed formula for the loss has a sign slip; their own tables give R/K = 10^(-0.04366 i - 2.294), i the key from 1, which is what's used.
- **The loss doesn't round the strike off: it steepens it.** The plan expected the hysteresis to soften the force pulse. Measured, the extra force while the felt is squashed further makes the pulse rise faster, so more loss is brighter, not darker (tenfold loss brightened middle C). What darkens the middle and the treble is the heavier, softer hammers. The setting's description says what it does: it takes some of the strike's energy.
- **The loss worked out against its own push.** Updated a substep at a time, the dashpot rings once its damping over a substep passes 2, which with the strings' give at the strike point would have taken up to 55 substeps a sample (the strikes cost 216% of real time). It's worked out semi-implicitly instead (c v / (1 + c give dt)), stable at any step and the same as the substeps shrink; a test strikes each key with eight times the substeps and finds the same strike within 3%. Each substep now pushes, turns and finds the strings' position in one pass over the modes, and a substep may turn the contact 0.4 radians (it was 0.25), still within 3% of the finer strike.
- **Heavier hammers bounce off the treble.** INRIA's 6 g treble hammers strike so near the strings' end that they leave with most of their energy: the strings take about 4% at C6 and 1.5% at C7 (the hammer tests checked 5%). It's the same without the loss, so it's the strike point, not the felt; a clue for 7.6, as a real treble hammer gives its strings more.
- **More partials matter under a heavy hammer.** A4's strike now settles only with its partials up to about 14 kHz (it was 3.5 kHz with the light hammers); the built-in `detail` renders them all.
- **16 more hand-picked sound tests marked as expected failures,** as 7.1 did for 6.5's: the middle and the treble now sound 2 to 5 dB quieter and darker, so the moderate notes those tests play (velocity 51) fall at the edge of what the analysis hears as a note (A4's spectral flux is 0.998 against its 1.0 threshold), A4 glides 0.12 cents where 0.1 was allowed, and E2's fitted B reads 6% high. Each is listed with its reason in `analysis/tests/conftest.py`, for 7.5's fit and 7.6's review. Lowering the analysis's onset threshold was tried and dropped: it found A4 but split a held bass note in two.
- **An analysis fix found on the way:** a faint resonance under a note (the board's lowest modes, now within 40 dB of A4's quieter partials) is no longer named as a pitch *and* no longer takes the note's partials as its overtones, which had left A4 with no pitch at all.
- **Felt stiffness is left to 7.5.** It's the strongest lever on the middle register's brightness (a tenth of the stiffness brings middle C's into the references' spread), but INRIA measured it, so it's fitted within physical bounds in 7.5 rather than guessed here.

**Acceptance checks:**
- A hammer struck against a rigid surface shows a hysteresis loop, and its contact shortens as it's struck harder, as Stulov measured. *Done: struck on a string, the felt's force runs above its spring force while it's squashed further and below it as it recovers (over 5% each way), and not at all without the loss; the contact still shortens as the hammer speeds up (the existing contact tests).*
- Against the references, the middle register's brightness and its partials' balance move into the references' spread, or the comparison shows how far they still are. *Not yet; the comparison shows how far: 149 of 269 measurements outside the spread (142 before), 16 gaps closed and 23 opened. The treble improved most (A5 and A6's brightness and 2nd and 4th partials now within). The middle is still too bright: middle C's brightness early is 3.0 times its fundamental (the Steinways 1.0 to 1.9), its 3rd to 6th partials 3 to 15 dB over, and A4's 2nd partial is 8 dB over its fundamental where the Steinways' is 6 to 21 dB under, a weak fundamental more than a loud partial. The bass (A1 to A3) turned too dark: in 22 of 28 balance gaps there its upper partials are too quiet. Decay is unchanged (57 gaps, 7.3's work).*
- Every string of every key ringing stays under half the time budget; the strike's own cost stays under the full budget. *Done, narrowly: 88 strings at 44 to 49% of real time; 88 strikes at once 82 to 87% at full velocity and 93 to 97% at the softest, whose longer contacts cost most. The benchmark now times the softest strikes, the worst block. The strike has little room left: 7.5's fit should keep an eye on it.*
- **Found on the way, not 7.2's:** the step 0.6 acceptance test of a flood of control messages counts 50 late blocks, on main as on this branch: one per round of 88 notes struck at once. The strikes' first few milliseconds, with every hammer on its string, cost more than real time even where the 10 ms block averages under it. It's for the owner's review (the acceptance tests aren't in the gate: they need a sound device).

## 7.3 Where the high partials lose their energy

**What:** high partials that ring as long as a real piano's.

**Includes:**
- **Each partial's losses taken apart:** what it loses to the air, inside the steel, and to the bridge, for every key, reported beside the decay measured on the references.
- **The fix the breakdown points to:** most likely the bridge and the board's mass and stiffness above a few kHz, where a real bridge barely moves and so takes little energy, while ours keeps taking it.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **The breakdown is a command, `piano-lab losses`,** beside `piano-lab render`: the web server reads the settings and the audio service prints, as JSON, each key's first 8 partials: what one string loses alone to the air, its steel's viscoelasticity, its heat and the bridge, and what its strings lose struck together. `npm run compare` writes it for every key (`losses.json`) and sets the compared notes' beside their measured decay in `comparison.md`. It's the physics with no render, so it takes seconds.
- **The plan's guess was wrong: the bridge isn't what takes the high partials.** Taken apart, the bridge's share falls above a couple of kHz. What took them was the steel's thermoelastic loss, a constant 1/Q of 2.03e-4 that Issanchou et al. fitted to a 0.43 mm electric guitar string, which alone takes 17 dB/s at 3 kHz: more than the 14 to 16 dB/s the reference pianos' partials lose there in all.
- **Zener's thermoelasticity replaces the guitar string's constant.** A bent wire's stretched side cools and its squeezed side warms, and the heat flowing across it is the loss: 1/Q = strength w t / (1 + (w t)^2), times bending's share of the mode's energy, with t = d^2 / (13.55 D) for a round wire of diameter d. Every value is steel's: its expansion, heat capacity, diffusivity and Young's modulus. Its peak is near 30 Hz for a 1 mm core, far below the partials, so piano wire loses little to its heat (under 0.1 dB/s at A4's 8th partial, against 19 dB/s to its viscoelasticity). No setting is added. The longitudinal modes, which stretch the whole cross-section alike, lose nothing to it either. The analysis's own string model (`analysis/tests/strings.py`) follows.
- **The viscoelastic loss angle stays Issanchou's,** though fitted to the same guitar string: it's what grows with frequency above 3 kHz, and 7.5's fit, against the references, is where it's settled.
- **Two tests' bounds moved with the physics.** The hardest strike now stretches middle C by 5.1 cents at first (the test allowed 5): its high partials keep their energy longer and keep stretching it. And C8 struck softly, its hammer off within a few samples, matches the eight-times-finer strike within 3.7% (7.2's test allowed 3%, and C8 sat at the edge: a 0.2% change in its strings' losses tips it over). The bounds are now 6 cents and 4%.
- **A0's fundamental now holds nearly steady,** losing about 0.06 dB/s on its own: slower than the analysis tells from a held sound (0.1 dB/s, a T60 of 600 s), so it has no T60. The held-note test now accepts that when the slowest the string may die is slower still. Six sound tests that 6.5 and 7.2 had marked as expected failures now pass and are back in force: E2, F2 and C7's fitted inharmonicity, the built-in strings' stiffness, the top keys' dampers, and the partials a strike can't sound.
- **What's left in the middle partials is the unison's first stage.** Struck together, a key's strings lose the bridge's share once for each string (A4's 3rd to 8th partials lose 23 to 36 dB/s at first), until their detune drifts them apart into the aftersound. Measured over the first second, the middle register's 2nd to 5th partials still fall too fast. That's the bridge and the board's give, and their strings' detune: 7.4 and 7.5's work, not the steel's.

**Acceptance checks:**
- The breakdown is reported for every key. *Done: `piano-lab losses`, and `npm run compare`'s `losses.json` and its table in `comparison.md`.*
- The high partials' decay rates fall within the references' spread over the first second, or the comparison shows how far they still are. *Mostly done. The partials from 2 to 4 kHz now lose 12.9 dB/s over their first second (median; the Steinways 18.2), where they lost 29.8; from 1 to 2 kHz, 16.4 (the Steinways 13.0, ours 26.1 before); from 500 Hz to 1 kHz, 17.5 (12.5; 21.4 before). Decay gaps fell from 67 to 58 of 136, the 5th to 8th partials' from 34 to 24; 140 of 272 measurements are outside the spread (149 before). A4's 3rd to 6th partials and middle C's 4th to 8th now land within it. Still outside: the low partials of the middle (A3's 5th, A4's 2nd, middle C's 3rd), which lose 20 to 30 dB/s where the Steinways lose 7 to 18, the unison's first stage; and A1's 2nd and 5th partials, on the board's modes.*

## 7.4 The board radiates from both faces

**What:** a board that isn't set in a wall.

**Includes:**
- **Both faces:** the board's underside radiates too, in opposite phase, so in the bass, where the way round from one face to the other is short against the wavelength, the two largely cancel. 6.5's board radiates from its top face only, as if set in a wall, which keeps the bass's fundamentals strong.
- **The rim's depth** (`soundboard.rimDepth`, 200 mm built in): how far the rim reaches below the board. The underside's sound goes round it, so a deeper rim cancels less of the bass. It changes how the board is heard, not how it rings, so it reaches the playing piano at once, without solving the board again. The rim's shape, the case and the lid come in milestone 8; until then an upright's board, whose back faces the case's back and the wall, is heard round the same depth.
- **Each note's level against middle C** (`level` in the comparison): the comparison now checks how loud each note's first second is against middle C's at the same loudness, as each close reference's fixed microphones tell it. Without it, a change that makes the whole bass quieter looks like no change.

**Decided while building it** (each Claude's call during the unattended run, for the owner's review):
- **The underside is heard round the rim.** Each patch's underside pushes the air the other way, and its sound takes the shortest way along the board to a point of its edge (from its mesh: every element side no other shares), down the rim's depth and back up outside it, then straight to the ear. Both faces count fully, as the Kirchhoff approximation of a bare board has it; the rim is only a longer way round. No source at hand gives a piano's way round, so this one is our own. Taking less of the underside would need a diffraction coefficient for the edge; the usual knife-edge one is for short wavelengths, and at long ones it would stop the cancelling at 6 dB, which isn't what a bare board does.
- **One way round per patch, for now.** Each patch's underside takes only its shortest way round, one path length, so the two faces interfere sharply at some pitches: with any rim, A4 is 3 to 5 dB quieter against middle C than with none (−4.7 dB at 200 mm, where the references have +0.5 and +1.0), and at the tests' soft touch it's no longer found as a note in one more sound test (`test_the_tuning_reference_moves_every_pitch`, now expected to fail, as are several A4 tests since 7.2). A real edge diffracts along its whole length, which would smooth such dips; summing over the whole edge costs every mode, patch and edge point at each rebuild, so it's left as a clue for 7.6 and milestone 8's rim. A0's 9th partial is also no longer found beside its missing 8th (`test_a_strike_cant_sound_the_partials_with_a_node_where_it_lands`, expected to fail again).
- **Only the board's modes radiate from both faces.** Above them, heard directly, the board shades its own underside, and the top face alone is heard, as before.
- **A rim 200 mm deep, not a bare board.** A bare board (no rim) cancelled the bass's fundamentals best against their own partials (123 measurements outside the spread, against 134 with the rim), but it made every note from A0 to A2 about 6 dB quieter against middle C than both references have it (A2 at mf: −3.9 dB, the references +2.5 and +3.6), and the bass's low notes too quiet to find their pitch in the sound tests. A rim 200 mm deep, about a grand's below its board, puts A0 to A2 within the references' levels (A0 +2.7, A1 +2.4, A2 +3.5 dB against middle C at mf, the Piano Bar +3.2, +2.7, +3.6). The top face alone had them about 6 dB too loud.

**Acceptance checks:**
- The bass's fundamentals, against their upper partials, fall within the references' spread. *Partly done. Balance gaps fell from 63 to 54: A2's partials, which sat 10 to 30 dB too quiet under a fundamental that was too strong, are now within the spread at mf but for the 3rd. A1's 3rd, 4th and 6th are still 3 to 5 dB under the spread: its fundamental still too strong. Middle C's 4th to 6th partials are 4 to 15 dB too loud against its fundamental, which is too weak there (a clue for 7.5 and 7.6). Of 291 measurements, 140 are outside the spread: 134 of the 273 measured before (140 in 7.3), and 6 of the 18 new levels: A6 15 to 28 dB too quiet against middle C at pp and mf, A3 3 dB too loud at pp and mf, A4 and A5 one each.*
- The stereo picture still has the bass to the left and the treble to the right, measured against the binaural reference. *Done, as before: 5 lean gaps, as in 7.3 (middle C leans 5.6 dB left at mf, where the binaural head is within 3 dB of the middle).*

## 7.5 Fitting the built-in piano

**What:** the built-in piano's physical settings, chosen by the references.

**Includes:**
- **A fitting tool** that renders notes over the physical settings that shape the tone (the hammer's felt and mass, the strike position, the board's loss factor, ...), each within physical bounds, scores each against the references, and finds the best.
- **The built-in values** become the fitted ones, each still a physical quantity a piano maker would recognise.

**Acceptance checks:**
- The fit stays inside physical bounds, and the built-in piano scores better against the references than before it.
- The sound-quality tests pass, or each failure is explained in 7.6.

## 7.6 What still disagrees

**What:** the mismatches no setting closes, written up.

**Includes:**
- **A written review** of what still disagrees with the references after the fit, the pattern in it, and the physics each pattern points at, ranked. It feeds the modelling review after the MVP and the slow reference model.

**Acceptance checks:**
- The review is in the plan, each mismatch with its measurement and its suspected cause.
