# Milestone 5: Unisons, bridge and stretching strings

**Goal:** a note that lives as it fades. Until now each key was one string whose decay was drawn as a curve (`string.decayT60`) and whose high partials died by a fitted amount (`string.partialLossT60`). A real note's strings end on a bridge that gives a little under them, so they lose their energy to it, and most keys have two or three strings, tuned a hair apart, that push on that bridge together: they drift in and out of step, and the note falls fast at first and then rings on quietly (the aftersound). Played hard, a string stretches as it swings, so its pitch glides, its partials mix into new ones and it rings along its own length too. This milestone builds all of that from the piano's parts, with nothing fitted.

**Done when:**
- Each key's strings end on a bridge that gives as measured bridges do, and each mode's decay comes from what it loses there, inside the string and to the air. `string.decayT60` and `string.partialLossT60` are gone, with no scale in their place.
- Each key has the strings its piano gives it (one, two or three), tuned apart by a unison curve and coupled through the bridge, so notes decay in two stages and beat as real ones do, measured by the analysis.
- A loud note's strings stretch as they swing: its pitch glides as it fades, phantom partials appear, and the bass rings with its strings' longitudinal modes.
- The benchmark stays within budget, with every string of every key ringing.

**What it won't sound like yet.** Notes fade, beat and sing on as a piano's do, and loud bass notes have their bite. Later milestones still have to add these:
- The soundboard's body, the strike's knock, and the other strings ringing in sympathy (milestone 6). Until then each key's bridge is a stand-in with a measured bridge's give, and the keys don't hear each other.
- The room (milestone 10).

## Steps

| Step | What | Status |
|---|---|---|
| [5.1](#51-the-bridge-and-the-strings-losses) | The bridge and the strings' losses: each mode's decay from what it loses to a measured bridge, inside the string and to the air | Done |
| [5.2](#52-unisons) | Unisons: each key's one, two or three strings, tuned apart by a curve and coupled through the bridge, so notes decay in two stages | Done |
| [5.3](#53-stretching-strings) | Stretching strings: a loud string's pitch glide, phantom partials and longitudinal modes | Done |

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

**Decided while building it:**
- **The bridge is 10^3 kg/s, a pure resistance, the same at every key and frequency.** Ege and Boutillon's review of the measurements ("Synthetic description of the piano soundboard mechanical mobility", ISMA 2010, arXiv:1210.5688) puts bridges near 10^3 kg/s from 100 Hz to 1 kHz (Wogram, an upright's F#4; Giordano, JASA 1998, an upright's C4: 1 to 2 x 10^3 near a rib, 0.6 to 0.7 x 10^3 between ribs), about 100 times a string's own (5 to 10 kg/s). The fall above a few kHz is left out: the measurements disagree on where it starts, and the review puts Wogram's down to the measurement. None of them measured the bass bridge apart. Milestone 6's soundboard replaces it all. *Step 5.2 raised it to 2 x 10^3, still within the measured range: see there.*
- **What a mode gives the bridge:** T / (L Z) nepers per second, the same for every mode of a string, which is 2 f0 Z0 / Z with Z0 = sqrt(T mu) the string's own impedance. It comes from the work the mode's force on the bridge, T n pi / L times its size, does on a bridge moving at that force over Z, against the mode's energy.
- **The string's own losses are Valette and Cuesta's,** as Issanchou, Bilbao, Le Carrou, Touzé and Doaré write them (JSV 393, 2017, eq. 12), with their values: the air's viscosity 1.8 x 10^-5 kg/(m s) and density 1.2 kg/m^3, on the string's outside diameter (its winding included); the steel's viscoelastic loss angle 4.5 x 10^-3 and thermoelastic 1/Q 2.03 x 10^-4, which they fitted to a steel string. Their viscoelastic term, 4 pi^2 mu E I delta f^2 / T^2, holds while the string's bending is a small share of its stiffness; it's written here in its general form, delta times bending's share, B n^2 / (1 + B n^2), which is the same on a real string and stays below delta on a string so stiff it's a bar, where theirs would grow without end.
- **Wound strings get the steel's losses:** no source at hand gives the copper winding's extra friction. Their thicker outside diameter adds to the air's drag.
- **What it sounds like:** the concert grand's single strings ring (T60 of the fundamental) about 9.8 s at A0, 9.4 s at C3, 5.1 s at C4, 3.3 s at A4, 1.5 s at C6 and 0.44 s at C8, each key from C3 up shorter than the one below; the 10th partial of C4 about 1.7 s. The old curve gave 30 s at A0 to 1 s at C8, so the bass is much shorter than before. Against Wogram's measured T20 of an upright's whole notes ("Decay of the piano tone", 1990: C3 3.8 s, D3 3.4 s, C4 1.7 s, D4 3.3 s, F#4 3.5 s, G4 0.7 s, A4 2.3 s), the single strings land within a factor of 3, C4 almost exactly. Fuller measurements along the keyboard (Martin, JASA 1947) couldn't be reached. Step 5.2's unisons will hasten each note's first fall and add its aftersound. *Step 5.2's stiffer bridge makes single strings ring about twice as long: 19.0 s at A0, 8.6 s at C4 (its 10th partial 1.9 s) and 0.70 s at C8.*
- **The analysis needed nothing new:** it already measures each partial's own decay (steps 1.1 and 2.2). The sound-quality tests changed with the sound:
  - The partials' levels are checked against the strike's, each faded by its own decay over the second the analysis listens.
  - The top keys' high partials die within a tenth of a second, so C7 and C8 are measured over their first 0.3 s and 0.1 s. Even so, C8's 4th partial (16.7 kHz) dies before the analysis hears it.
  - The odd-strings test tries the 10 mm bars only up to A4: from the treble up they're so tight (about 2 kN on 10 mm) that they give the bridge all their energy within tens of milliseconds, a thud with no pitch to measure.

## 5.2 Unisons

**What:** each key has the strings its piano gives it, and they sing together through the bridge.

**Includes:**
- **One, two or three strings a key, from the string scale:** how many strings each key has is the piano maker's choice, so it's part of each scale (4.3), read from the same sources as the rest of the scale, or from the makers' stringing where those leave it out. Each preset sets it with the rest of its scale. It's a curve under **Settings → Strings**, `string.strings`, in the curve editor (4.2) like the other settings along the keyboard, its points whole numbers from 1 to 3 (the owner's choice, on trying the first build). Each key takes the nearest whole number of the curve there, and each preset draws its stringing as steps between neighbouring keys. Any pattern can be drawn, even one no piano has, as with the strings' other settings. *The first build had two counts instead, the keys from A0 up with one string and then with two, as makers describe their stringing; in the UI, three strings was only implied, so it read clumsily.*
- **A unison curve** (the owner's choice): `string.unisonDetune`, how far apart a key's strings are tuned, in cents, along the keyboard, in the curve editor (4.2). A key's strings are spread evenly around its pitch (on a trichord -d, 0 and +d), with no randomness, so renders stay deterministic and each key's sound is plain to reason about. The built-in curve is a measured one, read from a source while building: concert tuners aim for unisons that don't beat, and strings coupled at the bridge pull into step when they're within a fraction of a hertz (Weinreich, 1977). Past what tuners leave, it goes to honky-tonk, for A/B/X listening.
- **Coupled through the bridge** (Weinreich, JASA 62(6), 1977): every string of a key pushes on its bridge (5.1), and the bridge's motion pushes back on each of them. The strings start in step, as the hammer strikes them together; they push hard on the bridge and lose energy fast, then drift out of step, and what's left pushes on it little and rings on. That is the two-stage decay and the aftersound, with the beats the detuning gives.
- **One hammer strikes them all,** as 4.4's strike, against all the strings it touches.
- **The cost:** a keyboard goes from 88 strings to about 230. All of them ringing must stay under half the time budget (milestone 2's target; about 37% expected, from 4.4's 14% for 88). The worst case of all 88 keys struck at once would take about 150% of its block if the strike were solved against each string apart, so it's solved more cheaply, e.g. against the unison's shared motion (decided while building, by measurement).
- **The analysis** measures a note's two-stage decay (its first fall and its aftersound) and its beats, extending 1.1's two-line decay fit.

**Left out, for the modelling review after the MVP** (the owner's choice): the soft pedal (una corda). Once keys have several strings it becomes possible: the action shifts so each hammer strikes only some of a key's strings, and the others ring along through the bridge. Until then, MIDI controller 67 and MusicXML's soft pedal stay reported and skipped.

**Acceptance checks:**
- Two- and three-string keys decay in two stages, with the first fall and the aftersound's level within what's measured on real pianos (source checked while building); single strings decay in one.
- A unison tuned perfectly doesn't beat and dies sooner; one detuned by the built-in curve beats and rings on, as Weinreich describes; honky-tonk detuning beats fast.
- The number of strings follows the scale: changing preset changes it.
- Every string of every key ringing, pedal down, stays under half the time budget; the worst case of all keys struck at once stays within its block.
- The engine-correctness tests still pass.
- Manual: you play it, and held notes sing on with a soft aftersound, without the beating sounding out of tune.

**Decided while building it:**
- **Curves can hold whole numbers only:** a curve setting can now say its points must be whole numbers, as the strings' count needs. Validation refuses a point between them. The editor snaps dragged points to whole numbers, steps them by one with the arrow keys, and draws the curve as piano-lab reads it, rounded.
- **The stringing:**
  - **The concert grand: 8 single strings and 5 double.** That's Steinway's own count as piano technicians relay it, and it gives the D's 243 strings. Chabassier and Duruflé model one string a key, and no primary source at hand confirms the count, so it's second-hand.
  - **The smaller grand: 8 single and 12 double. The upright: 14 single and 18 double.** These are counted from the markers of Bogucki, Włodarczyk and Nurowski's Fig. 4a, which gives the B the 236 strings their text says.
- **The built-in unison curve is a flat 0.5 cent between neighbours** (the owner's choice by ear, after 5.2 was merged). It was first 1 cent: listeners preferred unisons 1 to 2 cents apart (Kirk, JASA 31, 1959), and tuned grands measure about 1.5 cents (Campbell, Physics Today, April 2014). But with every key detuned alike, the beats of a held chord swept like a synthesizer, slowing over about 2 seconds as heard (likely as the fast-beating upper partials die first). At 0.5 cent the sweep is gone, and a trichord's outer strings are still 1 cent apart, at the low end of Kirk's range. No source at hand measures it along the keyboard, so the curve is flat. A trichord's strings sit at -d, 0 and +d, and a bichord's at -d/2 and +d/2.
- **A key's strings ring as its unison's modes, not string by string.** Each partial's strings, coupled through the bridge, are solved once when settings change:
  - **The modes.** They are the eigenmodes of Weinreich's equations, found as the roots of their secular equation (Golub, 1973) by Durand–Kerner. Each is rendered as one more mode, so a key costs its strings' modes and nothing else.
  - **How the strike divides.** A mode's share of the strings' average motion is what the strike gives it.
  - **Near an exceptional point.** Where the detune and the bridge's coupling nearly cancel, two modes merge and their shares grow without bound. So that a partial stays exact to render, its detune moves a fraction of a percent, as little as it takes to step off that point.
- **The hammer strikes the strings' shared motion.** While the hammer is on, each partial's average over the strings moves as one mode, struck against the hammer. The rest of the strings' motion rings on, unchanged by the hammer. When the hammer leaves, the shared motion is shared back out into the unison's modes. So 88 keys struck at once cost what 88 strings did, not 230.
- **Releasing a key damps each of its modes** as 5.1 damped each string's, whichever is faster: the string's own loss or the damper's.
- **Changing a key's number of strings while it rings** keeps each partial's average motion, so it doesn't click.
- **The bridge is now 2 x 10^3 kg/s, up from 5.1's 10^3, still within Giordano's measured 1 to 2 x 10^3.** With the strings coupled, the measured decays could be checked as measured, with the strings as they sound:
  - **One string alone.** One Eb4 string, its partners muted, falls at about 8 dB/s (Weinreich, Scientific American 240(1), 1979). 10^3 gave twice that.
  - **The first fall.** A struck unison's fundamental first falls at 6.6 dB/s at F2 and 12.6 dB/s at F3, against Martin's 8.3 and 13 ("Decay rates of piano tones", JASA 19(4), 1947, read from Burred's chart). Its aftersound falls at 0.8 and 1.6 dB/s.
  - **The whole note's level.** The level falls faster at first, because its upper partials die sooner: 13.6 and 22.3 dB/s, then 2.2 and 4.5 dB/s, against Martin's 2.7 and 3.8 for the aftersound.
  - **From F4 up.** The strings fall faster than Martin's piano: the fundamental at F4 by about 40%. A real bridge stiffens toward the treble, which one value can't follow; milestone 6's soundboard takes over.
  - **Single strings ring about twice as long as in 5.1,** as noted there.
- **The analysis:**
  - **The decay.** It is measured in up to three stages: the first fall, the aftersound and the release.
  - **Beats.** Each partial's beat rate is measured as `beatHz` in the report.
  - **What the stages miss.** At a built-in unison, the aftersound beats slowly (a beat every 3 to 4 seconds at 1 cent, slower at the built-in 0.5), too slowly for straight-line stages to tell a bend from a beat. The report often shows a held unison as one stage. So the sound-quality test fits its own lines: 0.05 to 0.5 s for the first fall and 2 to 7.5 s for the aftersound.
  - **Deep beats.** A sine's deep beats (honky-tonk with `detail = 1`) can look like a second onset to the onset finder. So the beat test measures the whole render.
- **The cost**, measured by the benchmark:
  - Every string of every key ringing takes 38% of real time, against the target of 50%.
  - All 88 keys struck at once take 57%.
  - The baseline is stored anew: one string costs 2.7 times as much as before, because it now rings as three.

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

**Decided while building it:**
- **No setting and no switch** (the owner's choice): the stretch comes from the design alone. Switching parts of the model on and off, to hear each alone, joined the list after the MVP.
- **The stretch is the string's average tension** (Bank and Sujbert, eqs. 5.21 and 5.24 in Bank's thesis, 2006): ES π²/(8 L² T) times the sum of n² |z_n|² over the partials, where ES is the steel core's stiffness times its area and z_n a partial's average motion over the key's strings. It's worked out every 64 samples, not every sample: it changes as the note's level does, far slower.
- **The glide:** each mode's pitch rises by the stretch over 2 (1 + B n²), its share of the tension that stiffness doesn't hold. On the concert grand, a fortissimo's first half second sounds 1.3 cents (E1) to 3.2 cents (A2) sharp of its fourth second; at MIDI velocity 51 it's under a tenth of a cent. The smaller pianos' shorter, slacker bass strings glide more: their F2 averages 5 to 8 cents sharp over a fortissimo's first second and a half. No source at hand measures a piano's glide, so the check is that it follows from the design. Bank's thesis (Fig. 5.1) places the piano where the stretch is small beside the string's tension, with an audible glide only from far harder strikes than a piano's, so the smaller pianos' bass is the place to listen for too much of it.
- **The glide stays below the Nyquist frequency:** a mode turns further by the first-order step scaled back onto its circle, an arctangent of the stretch, so it never grows, and a mode high enough to reach the Nyquist frequency is held below it. A piano's strings stay far inside both; a design no piano has (a 1 cm bar) is stretched by the hammer far past what steel could take and glides far sharp, safely.
- **Longitudinal modes at k/(2L) sqrt(ES/μ):** the core carries the stretch and the whole string's weight moves. G1's first is 687 Hz, against 690 Hz measured by Bank and Sujbert; E1's 582 Hz, against about 600 Hz measured by Podlesak and Lee (JASA 83(1), 1988). They decay by the wire's internal losses, as 5.1 has them: about 0.1 s, against Bank's measured 0.15 s.
- **How hard they're driven:** the stretch along the string drives them, through pairs of partials, n and n + k for the k-th mode (Bank's eq. 5.36). How much of that reaches the bridge is Bank's coupling, 0.35, within his 0.2 to 0.5. It puts E1's first longitudinal mode about 20 dB below its neighbouring partials, as Podlesak and Lee measured.
- **Phantom partials come from the longitudinal modes:** the pairs' sums ring through them. Only the pairs whose sums are within a few semitones of a mode (where it answers four times the steady stretch, 12 dB) are driven; the rest are far below the partials. The pairs whose own frequencies add to the mode's (m + n = k) are left out: they sit far below it.
- **Bank's shift rule:** a real string's longitudinal mode is pulled off a partial sum by their coupling, which a one-way model leaves out, so a mode is kept at least a quarter of the gap from its nearest sums (Bank's thesis, 6.3.4). Without it, a mode landing on a sum rang 6 to 14 dB louder than measured.
- **The cost goes where it's heard:** each key's longitudinal modes run while the hammer touches, then only while they're within 60 dB of the note; once they fall below, they stop until the next strike. A soft note's fall below it soonest. Each strike takes its key's modes from the settings, as it does the strike's own weights.
- **The cost**, measured by the benchmark: all 88 strings ringing take 48% of real time (up 30%), just under the target of 50%; all 88 keys struck at once take 74% (up 32%), within their block; one string costs 10% more. The glide alone costs about 2%. The baseline is stored anew. Little room is left under the target, so later steps that add cost will need to find savings.
- **The analysis and its tests:**
  - **Phantoms beside partials.** In the bass a phantom at the sum of two partials sits a few hertz from a string's own (A1's f6 + f7 is 3 Hz below its 13th). The pitch fit now takes the stronger peak where two would get the same partial number, so B isn't pulled by the phantom.
  - **The tests of the plain string play plainly:** at MIDI velocity 51 below C7, 89 from C7 and full at C8, where the glide is too small to measure and the phantoms are some 25 dB under their partials; softer, the analysis starts to miss notes, and the top keys ring too quietly. Their checks of partials take each partial's own peak, and count a phantom or a longitudinal mode as the stretch's. The test that more detail keeps the peak plays at full velocity, where the gain sets it.
  - **New sound tests:** a fortissimo glides down and a soft note doesn't (E1, A2); phantoms sound at the sums and grow faster than the note (E1, A1). The longitudinal modes sit within a few hertz of a partial, too close to tell apart in a render's spectrum, so their frequencies are checked in the engine's tests, against Bank and Sujbert's and Podlesak and Lee's measurements.
