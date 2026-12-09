# Milestone 9: Closing the gaps

**Goal:** a piano that sounds real, a gap at a time. After milestone 8, 113 to 120 of the 285 measurements still fall outside the references' spread, and by ear the piano is "a strange piano": more piano than synthesizer now, but not yet real. Each step takes the largest gap left, finds the physics behind it, estimates whether that physics can close it before modelling it, and measures the result against the references (milestone 7's tools: `npm run compare`, `npm run fit`, the sound tests).

**Done when:** the owner judges, by ear, that the piano is realistic enough to give it a room. There's no fixed list of steps: each is planned when the one before it is done, from what the comparison shows then.

**What it won't sound like yet.** The room (milestone 10): still dry, as in an anechoic room.

## Steps

| Step | What | Status |
|---|---|---|
| [9.1](#91-uneven-unisons) | Uneven unisons: each of a key's strings tuned and struck a little differently, as a real piano's are | Done |
| [9.2](#92-decays-measured-through-the-beats) | Decays measured through the beats: each partial's decay fitted over three seconds, smoothed, so where a unison's beats fall no longer sets it | Done |
| [9.3](#93-scalloped-ribs) | Scalloped ribs: each rib slopes down to about 5 mm over its last 15 cm, as real ribs do, leaving the board's rim supple and its modes as dense as a real board's; and the board damped as measured (2.3%) | Done |

**The gaps after 9.3, largest first:** the bass, where A1's fundamental sits on the board's new lowest mode (54.5 Hz against its 55 Hz): it booms, its partials 6 to 35 dB too weak beside it, and dies too fast (17 dB/s against 1 to 4), and the analysis hears A0 and E2 as several pitches, their partials split with the lowest modes (the real board's lowest few lose more at the rim, as Ege and Boutillon measured but without numbers to model; and its rim and case aren't rigid); a partial on a mode still falls a little too fast and one between them a little too slowly (middle C's fundamental 12 dB/s against 4 to 10, A3's 2nd 7 against 0.4 to 4); the treble too quiet and thin, now more so (A6 30 dB under middle C, against 2 to 14), as the supple board radiates the middle more; A4's notch, which waits for the slow reference model (8.1). By ear (the owner, after 9.1), something above C6 rings on too long: to be found by listening.

*The gaps after 9.2 were:* the tenor's and the middle's low partials ring too long (middle C's fundamental falls 1.3 dB/s where both Steinways fall 5 to 8, A4's 2nd 0.9 against 5 to 7, A2's 3rd to 8th 1 to 3 against 6 to 15); a few partials fall too fast on the board's modes (A3's fundamental, A1's 2nd). 9.3 took on the first.

**Decided before building it:**
- **The same method as milestone 7.** Recordings are measured, never played or used to filter the output; what's fixed is the physics, with settings only for what a piano maker or technician sets and the physics can't derive.
- **Estimate first.** Each suspected cause gets a back-of-the-envelope estimate, and a probe with settings where it can, before any code: 9.1's first suspect was dropped that way.

## 9.1 Uneven unisons

**What:** each of a key's two or three strings tuned a little off in its own way, and struck a little harder or softer than the others, as on a real piano, instead of the perfectly symmetric unison the engine has had since 5.2.

**Why:** the largest gap 7.6 found is the middle's upper partials holding on, or swelling, in the first second where the references' die away (about 30 of the decay measurements). 7.6 blamed the strings sharing one point on the bridge. Two checks say otherwise:
- **The estimate:** once a unison's strings drift out of step, each loses its own share to the bridge, wherever it presses on it; separate bridge points would only change how the strings feel each other, and a unison's strings are a few millimetres apart, against bending waves about 25 cm long in the board at 1.3 kHz: a percent or so.
- **The losses are there:** middle C's 4th to 8th partials lose 9 to 23 dB/s with its strings moving together (`piano-lab losses`), near the references' 15 to 40, but 5 to 10 dB/s once they've drifted apart.
- **The detune probe:** with the strings tuned closer, middle C's upper partials land in the references' range (at 0.3 cents apart, 15 to 28 dB/s), but the whole piano moves away from the references (120 measurements outside at the built-in 1.2 cents, 141 at 0.3, 157 at 0.01). Real unisons aren't tuned closer either: expert-tuned grands measure about 1.5 cents between a unison's strings ("Evaluating musical instruments", Physics Today).
- **What's left is the symmetry.** Three equal strings tuned exactly -1.2, 0 and +1.2 cents apart and struck alike beat with a complete null: at 1.3 kHz each partial falls to nothing about 0.37 s after the strike, then swells back by about 1.1 s, which the first second's decay reads as holding on or rising. A real unison is never so even: each string's tuning is off in its own way, and the hammer meets its strings a little unevenly, which leaves the beats shallow and gives Weinreich's aftersound ("Coupled piano strings", JASA 62(6), 1977). The hammer's unevenness matters about as much as the mistuning (an IRCAM study, "Comparison of the effect of hammer striking irregularities and mistuning on the double decay of piano tones"; its text wasn't available, only its abstract's claim).

**Includes:**
- **Each string's own tuning:** each string of a unison sits at its own offset from the key's pitch, drawn for that key from a fixed seed, so every render is the same and each key has its own character. `string.unisonDetune` stays the typical gap between two of a key's strings.
- **Each string's own share of the blow:** the hammer's force splits among a key's strings unevenly, by weights drawn the same way. How uneven is a new setting, `hammer.unevenness`, a curve along the keyboard: the typical difference in force between two of a key's strings, as a percentage.
- **The strike's motion shared out as it was struck:** while the hammer touches, the strings still move as one, as since 4.4; when it leaves, what it gave them is shared among the unison's modes by the uneven weights, and what was ringing before the strike by its own.

**Acceptance checks:**
- In the engine's tests: with even weights the strike shares out as before; each unison's shares, even or uneven, add up to the whole motion; the offsets and weights are the same at every run and differ from key to key; nothing costs more while playing (the offsets and weights change only the coefficients worked out once).
- Against the references: the middle's upper partials (A3 to A4, partials 4 to 8, at mf) no longer rise in the first second where the references fall, and fewer decay measurements fall outside the spread than the 51 before, with the whole comparison no worse.
- The listening list gets an entry: a held middle C and A4, before and after, for the beating.

**Decided while building it:**
- **The strings' offsets are drawn evenly within 1.5 times `string.unisonDetune` of the pitch,** so two of a key's strings are `unisonDetune` apart on average, as the setting always said, and the fitted 1.2 cents (7.5) keeps its meaning. Some keys draw two strings close together (at 1.2 cents, C4's two lower strings are 0.46 cents apart), which lock and fall together for seconds, as a real unison sometimes does; the engine test of the two-stage decay moved from C4 to D4, whose strings drew well apart.
- **The hammer meets the strings' average while it touches, as before.** Split unevenly, the strings it meets give a little less than one k times as heavy (by the weights' spread squared, about 1% at 20%): inaudible, so the strike itself is unchanged, and only how its push is shared out after it leaves is new.
- **Strings off the solved board** (where the bridge doesn't give) now sound at their strings' average, not at their lowest string's, as the symmetric offsets had them: a slip that didn't matter while the offsets were symmetric about the pitch's tuning.
- **`hammer.unevenness` is built in at 0 for now** (the owner's choice; as 0.01%, the least a curve takes, as its values are drawn through their logarithms), measured against 20% (the estimate) and 40%. With each string's own tuning, against the references (outside the spread, of 285; decay checks among them):

  | Unisons | Outside | Decay |
  |---|---|---|
  | Symmetric (before 9.1) | 120 | 51 |
  | Own tuning, strike even (built in) | 115 | 45 |
  | Own tuning, 20% uneven | 120 | 49 |
  | Own tuning, 40% uneven | 122 | 52 |

  The swells are gone: middle C's 5th and 6th partials rose at +4 and +8 dB/s, and now fall; at 0% no compared partial rises. But an uneven strike puts more into the strings moving against each other, which ring on, and the middle's upper partials already fall too slowly (middle C's and A4's 4th to 8th at 5 to 10 dB/s, the references 9 to 37). So the unevenness waits for the step that fixes those losses, and is measured again then; 20% stays the physical estimate. *(9.2 found those slow upper partials were mostly the one-second measurement's, and measured the unevenness again: still no better.)*
- **Not refitted.** The built-in piano keeps 8.1's fit: the next step changes the strings' losses, and the fit is run after it.

## 9.2 Decays measured through the beats

**What:** the comparison measures each partial's decay so that where a unison's beats happen to fall no longer sets it: a line fitted over its first three seconds, to its level averaged as power over half a second, and stopped 10 dB above the recording's noise.

**Why:** after 9.1, by ear, the piano still rang on, and the comparison blamed the middle's upper partials, falling too slowly. Fixing that, three physical causes were tried in turn and none closed it:
- **The board's loss** (0.02, as Ege and Boutillon measured, against the fitted 0.0119): the whole comparison closer, the decays not.
- **Wider unisons** (2 to 5 cents apart): A4's upper partials in range, but A6's fundamental from too slow to too fast, and the whole comparison much worse (141 to 152 outside, against 115).
- **The bridge twisting under strings pinned off its middle** (a beam's torsion, resisted by the board, its strings 8 to 12 mm off its centre line): each string's bridge loss 20 to 40% higher in the middle's upper partials and two to four times in the treble, but the comparison barely moved (115 to 111).

Then, set beside the recordings over time, ours turned out to fall as the real pianos do: Iowa's A4 drops its 4th partial 29 dB in 0.4 s and then hovers, beating, as ours does; over 2.5 s the Steinways' A5 and A6 fundamentals fall 33 to 49 dB, ours 37 to 51. The first second's straight line lands wherever the beats fall: moving its start by 0.15 s turned the Piano Bar A4's 5th partial from −21.8 dB/s to +1.0, and a made-up unison falling at exactly 12 dB/s reads anywhere from 6.7 to 18.2. Most of the decay gaps were the measurement's.

**Includes:**
- **The new decay** (`decay n` in the comparison, `analysis/pianolab_analysis/compare.py`): from 0.1 s to 3.1 s after the onset, the partial's level averaged as power over 0.5 s (so the line runs from the first full half-second's middle, 0.35 s, to the last's, 2.85 s), a line fitted to it until it comes within 10 dB of the recording's noise at its frequency (the quieter of the second before the note and the recording's last second), with at least a second to fit or no rate. The compared notes are rendered held 3.5 s, 4.5 s apart (were 3 and 4), so the three seconds end before the damper.
- **Tests of the measure:** the made-up unison above, its beats moved six ways, reads 12 dB/s within 1 every time; falling 30 dB/s into hiss, the fit stops above it and reads 30 within 3; and a partial lost in the hiss from the start gives no rate.
- **The known gaps re-measured** (`analysis/tests/reference_gaps.txt`): 26 closed, 37 opened, 126 in all (115 before) of 290.

**Decided while building it:**
- **Measured, not modelled.** None of the three physical changes is kept: none closed a gap the new measure shows, and each would have moved the piano away from a real one to chase the old measure. The bridge's twist is real physics, but a small effect here: noted for the slow reference model (8.1's), not built.
- **Three seconds, smoothed over half a second,** because a unison's upper partials beat 1 to 3 times a second: half a second's average takes the beats out, and three seconds holds several. Its fundamental's beats, once every few seconds, are slower than any window a recording's noise allows, and still move it a little: both references' fundamentals do the same.
- **What the honest measure shows** (the gaps after 9.2, above): the upper partials of the middle and treble now fall within the two Steinways', which agree closely with each other; the low partials of the tenor and middle ring too long, which the first second's fit hid under the beats.
- **Strike unevenness stays at 0,** measured again as 9.1 promised: 129 outside at 20% and at 40%, against 126.
- **Not refitted.** The board's loss at 0.02 brings the whole comparison closer (110 outside), but barely moves the low partials; the fit is run once the step that takes on those has.

## 9.3 Scalloped ribs

**What:** each rib stands its full height (26 mm on the grands) along its middle and slopes straight down to 5 mm over its last 15 cm at each end, as real ribs are cut; and the board's modes damped as a real board's are measured, a loss factor of 2.3% (was 0.0119). Two new board settings: `ribEndHeight` (5 mm) and `ribTaper` (150 mm).

**Why:** after 9.2, the tenor's and middle's low partials rang too long: middle C's fundamental fell 1.3 dB/s against the Steinways' 5 to 8. A string loses its energy through the bridge, and how much depends on where its frequency falls among the board's modes: those ringing too long fell between them (a tenth of the board's average there), those falling too fast on them. Our board had too few modes: 0.03 to 0.045 per hertz below 700 Hz, where Ege, Boutillon and David measured 0.06 on an upright, and a grand's larger board should have more, not fewer. The cause was the ribs: ours ran full height to the rim, stiffening it, where real ribs are scalloped down to about 5 mm over their last 10 to 25 cm (Ege, Boutillon and David, arXiv:1212.2323, appendix C; a Steinway patent, EP0012558, calls conventional ribs "scalloped on the outer ends").

Scalloped, the board had a real board's modes but not its damping: its loss, 0.0119, had been fitted in 7.5 under the decay measure 9.2 replaced, where the same authors measured 1 to 3%, 2.3% on average below 1.2 kHz, and modes overlapping 30% at 150 Hz to 70% at 550 Hz (ours at 0.0119, about 40% at 550 Hz). Its new, lightly damped low modes made A1 boom on the 54.5 Hz one and the keys on its middle modes 3 to 4 dB louder (A4 alone clipped). Denser modes and wider ones go together, so the measured loss is part of the same step (the owner's choice).

**Includes:**
- **The scallop** in the board's finite elements (`sound-engine/models/src/soundboard_modes.cpp`): each rib's height at each point by how far it is from the rib's nearer end; and in the board's mass (`board_sound.cpp`), each rib weighed by its shape.
- **The two settings,** in the web UI's board settings beside the rib height, with the upright's measured shape as every piano's default (no grand's has been published); and in the user manual.
- **The board's loss** at 2.3% on all three pianos.
- **Full scale recalibrated:** the loudest key played alone is now G♯4, on one of the board's modes, at about 7.6 Pa (`fullScalePressure`, 15 since 7.7, when D6 led): the supple, damped board radiates the middle more and the treble less. The sound-quality tests play at volume 1.27 (2.5 before), the same sound.
- **Tests:** the grand scalloped rings lower (its lowest mode under 0.8 of the same ribs' full to their ends) and denser, at least 0.05 modes per hertz from 300 Hz to 1.3 kHz; a scalloped rib weighs what its shape does. The upright's lowest modes are still checked against Ege's clamped model with the ribs one height all along, as that model has them.
- **Tests moved by the denser modes:** several engine tests had picked notes clear of the old board's modes, and now some lie on one: they pick others (the Weinreich test D3, the exceptional point F1, the held string's on-mode case A1), or allow what folding a mode into a string can't follow (`models::unison`: on a mode, a unison's motion within 7% once the beating dies, not 5%; A4 retuned within 0.25 Hz, as it rang louder at its old pitch). Seven sound-quality tests on A0, A1, E2 and C2, where the strings meet the board's lowest modes, join the expected failures (`analysis/tests/conftest.py`); 17 expected failures from earlier steps now pass, left listed for 7.6's review.
- **The known gaps re-measured:** 107 outside (126 before) of 289: 61 closed, 42 opened.

**Decided while building it:**
- **Two settings, not a fixed shape** (the owner's choice): both are dimensions measured on a real board, like the rib height, not scales.
- **The scallop's length in centimetres, not a share of the rib:** the measured ribs' scallops run 6 to 26 cm whatever the rib's length (31 to 100 cm). A third of each rib, tried first, cut a grand's long ribs back too far.
- **The loss measured, not fitted** (the owner's choice to include it): 2.3% is Ege and Boutillon's mean, within the 1 to 3% they and others measure, and it puts our modes' overlap where theirs is. Their lowest few modes lose more, at the rim; they give no numbers, so it's left out, and with it the bass's boom.
- **Each change's share:** the ribs alone took the comparison from 126 outside to 111, the measured loss on top to 107. The ribs moved the board from 77 modes below 1.5 kHz to 87, its lowest from 82.4 Hz to 54.5, and 0.055 to 0.07 modes per hertz from 300 Hz up. Middle C's fundamental falls 12 dB/s (1.3 before; the Steinways 4 to 10), A4's 2nd 6.5 (0.9; 3.9 to 9.2).
- **Not refitted:** the fit (7.5) tuned the hammers and the board's loss together, under the old decay measure; with the loss measured now, refitting the hammers alone is a step of its own, once the bass's lowest modes are settled.
