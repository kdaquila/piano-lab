# Milestone 5: Unisons, bridge and stretching strings

**Goal:** a note that lives as it fades. Until now each key was one string whose decay was drawn as a curve (`string.decayT60`) and whose high partials died by a fitted amount (`string.partialLossT60`). A real note's strings end on a bridge that gives a little under them, so they lose their energy to it, and most keys have two or three strings, tuned a hair apart, that push on that bridge together: they drift in and out of step, and the note falls fast at first and then rings on quietly (the aftersound). Played hard, a string stretches as it swings, so its pitch glides, its partials mix into new ones and it rings along its own length too. This milestone builds all of that from the piano's parts, with nothing fitted.

**Done when:**
- Each key's strings end on a bridge that gives as measured bridges do, and each mode's decay comes from what it loses there, inside the string and to the air. `string.decayT60` and `string.partialLossT60` are gone, with no scale in their place.
- Each key has the strings its piano gives it (one, two or three), tuned apart by a unison curve and coupled through the bridge, so notes decay in two stages and beat as real ones do, measured by the analysis.
- A loud note's strings stretch as they swing: its pitch glides as it fades, phantom partials appear, and the bass rings with its strings' longitudinal modes.
- The benchmark stays within budget, with every string of every key ringing.

**What it won't sound like yet.** Notes fade, beat and sing on as a piano's do, and loud bass notes have their bite. Later milestones still have to add these:
- The soundboard's body, the strike's knock, and the other strings ringing in sympathy (milestone 6). Until then each key's bridge is a stand-in with a measured bridge's give, and the keys don't hear each other.
- The room (milestone 7).

## Steps

| Step | What | Status |
|---|---|---|
| [5.1](#51-the-bridge-and-the-strings-losses) | The bridge and the strings' losses: each mode's decay from what it loses to a measured bridge, inside the string and to the air | Not started |
| [5.2](#52-unisons) | Unisons: each key's one, two or three strings, tuned apart by a curve and coupled through the bridge, so notes decay in two stages | Not started |
| [5.3](#53-stretching-strings) | Stretching strings: a loud string's pitch glide, phantom partials and longitudinal modes | Not started |

**Decided before building it** (for the whole milestone):
- **The strings stay modal** (the owner's choice): each string is still its modes, as in 4.4, and the strings of a key are coupled through the bridge's motion, which every mode pushes on and which pushes back on every string. Digital waveguides, the other classic way to couple strings, would mean rebuilding 4.4's strike and would hide the link between each mode and the sound that the in-app explanations after the MVP are to show.
- **Derived, with no scales to override it** (the owner's choice): decay comes from the bridge, the string and the air, and nothing scales it. As settings grow, every knob added makes a good sound harder to find, so what can be derived is ([vision.md](../vision.md#the-pianos-settings-describe-the-piano-derive-the-rest)). The roadmap's "`decayT60` becomes one overall sustain scale" is dropped. **Left out, for the modelling review after the MVP:** an overall sustain scale, and one for the high partials' losses, should the derived decay ever need a nudge by taste.
- **Strings swing up and down only** (the owner's choice), toward and away from the soundboard, where the hammer pushes them. **Left out, for the modelling review after the MVP:** the sideways swing. A real string also swings sideways; it hardly moves the bridge, so it keeps its energy and gives the aftersound a second source (Weinreich, JASA 62(6), 1977), the only one on single strings, which have no partner to drift from. Unisons already give the two-stage decay and the swells on every key with two or three strings, and the sideways swing would double the strings' cost, past the CPU target (about 74% of the time budget with every string ringing, against 50%). If the low bass's single strings sound too plain, it can come back, perhaps with only its lowest partials.

## 5.1 The bridge and the strings' losses

**What:** each mode decays by what it really loses, not by a drawn curve.

**Includes:**
- **The bridge gives a little.** Each key's string ends on a bridge that moves under the string's push and takes energy from it each cycle, as measured at real bridges: an impedance of about 1 to 2 x 10^3 kg/s at low frequencies (lower between the soundboard's ribs), falling above a few kHz (Giordano, JASA 1997 and 1998; Ege, Boutillon and Rébillat, J. Sound Vib. 2013; the values read while building). A mode loses more the better its string's own impedance matches the bridge's, so the bass, with its heavy strings, loses differently from the treble.
  - **Built in, not a setting:** the bridge is a stand-in until milestone 6's soundboard replaces it, so it isn't a knob that would only last a milestone.
- **The string's own losses,** from Valette and Cuesta's model (Cuesta and Valette, Acustica, 1988; Valette and Cuesta, "Mécanique de la corde vibrante", 1993), as each string is designed (4.3): the air's drag, which depends on the wire's radius and matters most low down, and the steel's internal friction, which grows with the square of the frequency, so high partials die faster. Wound strings lose more in their winding; how much is read from a source while building.
- **What it replaces:** `string.decayT60` and `string.partialLossT60` are reported as no longer used, with why, and dropped on the next save, as 4.3 and 4.4 did for the settings they replaced. The damper (`string.releaseT60`) is unchanged.
- **The analysis** measures each partial's own decay, if it doesn't already, so the derived losses can be checked partial by partial.

**Acceptance checks:**
- Each key's decay, measured on renders, falls within the range measured on real pianos along the keyboard (source checked while building), and its partials die faster as they rise, as measured.
- Changing a string's design (its length, wire or winding) changes its decay as the physics says it should, e.g. a thicker wire loses less to the air.
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free settings changes.
- Manual: you play it, and the bass sustains long while the treble dies quickly, as on a piano, with nothing drawn to make it so.

## 5.2 Unisons

**What:** each key has the strings its piano gives it, and they sing together through the bridge.

**Includes:**
- **One, two or three strings a key, from the string scale:** how many strings each key has is the piano maker's choice, so it's part of each scale (4.3), read from the same sources as the rest of the scale, or from the makers' stringing where those leave it out. Each preset sets it with the rest of its scale.
- **A unison curve** (the owner's choice): `string.unisonDetune`, how far apart a key's strings are tuned, in cents, along the keyboard, in the curve editor (4.2). A key's strings are spread evenly around its pitch (on a trichord -d, 0 and +d), with no randomness, so renders stay deterministic and each key's sound is plain to reason about. The built-in curve is a measured one, read from a source while building: concert tuners aim for unisons that don't beat, and strings coupled at the bridge pull into step when they're within a fraction of a hertz (Weinreich, 1977). Past what tuners leave, it goes to honky-tonk, for A/B/X listening.
- **Coupled through the bridge** (Weinreich, JASA 62(6), 1977): every string of a key pushes on its bridge (5.1), and the bridge's motion pushes back on each of them. The strings start in step, as the hammer strikes them together; they push hard on the bridge and lose energy fast, then drift out of step, and what's left pushes on it little and rings on. That is the two-stage decay and the aftersound, with the beats the detuning gives.
- **One hammer strikes them all,** as 4.4's strike, against all the strings it touches.
- **The cost:** a keyboard goes from 88 strings to about 230. All of them ringing must stay under half the time budget (milestone 2's target; about 37% expected, from 4.4's 14% for 88). The worst case of all 88 keys struck at once would take about 150% of its block if the strike were solved against each string apart, so it's solved more cheaply, e.g. against the unison's shared motion (decided while building, by measurement).
- **The analysis** measures a note's two-stage decay (its first fall and its aftersound) and its beats, extending 1.1's two-line decay fit.

**Acceptance checks:**
- Two- and three-string keys decay in two stages, with the first fall and the aftersound's level within what's measured on real pianos (source checked while building); single strings decay in one.
- A unison tuned perfectly doesn't beat and dies sooner; one detuned by the built-in curve beats and rings on, as Weinreich describes; honky-tonk detuning beats fast.
- The number of strings follows the scale: changing preset changes it.
- Every string of every key ringing, pedal down, stays under half the time budget; the worst case of all keys struck at once stays within its block.
- The engine-correctness tests still pass.
- Manual: you play it, and held notes sing on with a soft aftersound, without the beating sounding out of tune.

## 5.3 Stretching strings

**What:** a string played hard stretches as it swings, and you hear it.

**Includes:**
- **The stretch:** as a string swings, it gets longer, so its tension rises with the square of its motion. It's worked out from the string's design (its Young's modulus, core and length, from 4.3) once per sample, from the modes, and drives the three effects below. Nothing about it is a setting.
- **Pitch glide:** the extra tension raises every mode's pitch while the note is loud, so a fortissimo starts a little sharp and settles as it fades.
- **Phantom partials** (Conklin, JASA 105(1), 1999): the stretch mixes the modes, adding partials at the sums and differences of their frequencies, heard through the bridge. They grow faster than the note, so they come in at forte and give loud bass notes their growl.
- **Longitudinal modes** (Bank and Sujbert, JASA 117(4), 2005): the string also rings along its own length, far higher than its pitch, driven by the stretch, and heard through the bridge. They give a loud low note its metallic ring. Each key gets a small set of them, from its design.
- **The cost goes where it's heard:** the effects are strong in loud bass notes and tiny elsewhere, so they're worked out only where they're audible (decided while building, by measurement).
- **Maybe two PRs:** the glide and phantom partials first, then the longitudinal modes, if one is too big to review in a sitting.

**Acceptance checks:**
- A fortissimo note's pitch glides down as it fades, by about what's measured on real pianos (source checked while building); a pianissimo one doesn't, measurably.
- Phantom partials appear at the sums of the modes' frequencies, growing faster than the note with velocity; at pianissimo they're far below the partials.
- A loud bass note's longitudinal modes appear at the frequencies its design predicts (Bank and Sujbert give measured ones to check against).
- Soft playing sounds as it did after 5.2, measured.
- The engine-correctness tests still pass, and the benchmark stays within budget.
- Manual: you play the bass hard, and it has a real piano's bite and growl.
