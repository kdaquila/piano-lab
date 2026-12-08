# Milestone 9: Closing the gaps

**Goal:** a piano that sounds real, a gap at a time. After milestone 8, 113 to 120 of the 285 measurements still fall outside the references' spread, and by ear the piano is "a strange piano": more piano than synthesizer now, but not yet real. Each step takes the largest gap left, finds the physics behind it, estimates whether that physics can close it before modelling it, and measures the result against the references (milestone 7's tools: `npm run compare`, `npm run fit`, the sound tests).

**Done when:** the owner judges, by ear, that the piano is realistic enough to give it a room. There's no fixed list of steps: each is planned when the one before it is done, from what the comparison shows then.

**What it won't sound like yet.** The room (milestone 10): still dry, as in an anechoic room.

## Steps

| Step | What | Status |
|---|---|---|
| [9.1](#91-uneven-unisons) | Uneven unisons: each of a key's strings tuned and struck a little differently, as a real piano's are | Done |

**The gaps after 9.1, largest first:** the middle's upper partials still fall too slowly once a unison's strings drift apart (each string loses 5 to 10 dB/s where the references fall 9 to 37: the board takes too little from each string, or something else does); the bass fundamentals barely decay (the rim and the case taken as rigid); the treble is too quiet and thin; A4's notch, which waits for the slow reference model (8.1). The next step is chosen from these.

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

  The swells are gone: middle C's 5th and 6th partials rose at +4 and +8 dB/s, and now fall; at 0% no compared partial rises. But an uneven strike puts more into the strings moving against each other, which ring on, and the middle's upper partials already fall too slowly (middle C's and A4's 4th to 8th at 5 to 10 dB/s, the references 9 to 37). So the unevenness waits for the step that fixes those losses, and is measured again then; 20% stays the physical estimate.
- **Not refitted.** The built-in piano keeps 8.1's fit: the next step changes the strings' losses, and the fit is run after it.
