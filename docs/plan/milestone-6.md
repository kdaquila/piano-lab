# Milestone 6: Soundboard

**Goal:** a piano you hear through its soundboard. Until now each key's strings end on a stand-in bridge that gives the same at every key and frequency, the keys don't hear each other, and what you hear is the strings' push on that bridge, in mono. A real piano's strings end on bridges glued to a large ribbed spruce board. The board's modes decide how each string loses its energy, carry every string's motion to every other string whose damper is off, so they ring in sympathy, and radiate the sound you hear, spread from the bass on one side to the treble on the other. The hammer's strike reaches the board too, as the note's knock. This milestone builds the board from how a piano maker builds it, with nothing measured or fitted, and makes room for it in the time budget first.

**Done when:**
- The engine is fast enough for the board: all strings ringing take well under half the time budget before the board is added.
- Each preset has a soundboard described as its maker builds it (outline, thickness, ribs, spruce, how the strings lie across it), shown in a Soundboard panel with a live drawing, and its modes are solved from that description when it changes.
- Each key's strings end on the board's bridges at points derived from their lengths and layout, and the board replaces 5.1's stand-in bridge.
- You hear the board, in stereo, from the player's seat, with the strike's knock coming from the hammer's force reaching the board.
- Every string whose damper is off rings in sympathy, both ways, through the board.
- The benchmark stays within half the time budget, with every string of every key ringing through the board.

**What it won't sound like yet.** Notes have a body, a knock and a bloom, and spread across the stereo image as from the bench. A later milestone still has to add this:
- The room, and listening positions other than the player's seat (milestone 7).

## Steps

| Step | What | Status |
|---|---|---|
| [6.1](#61-faster-strings) | Faster strings: the string modes vectorised, so the board fits in the time budget | Done |
| [6.2](#62-the-soundboard-described-and-drawn) | The soundboard described and drawn: each piano's board as its maker builds it, how the strings lie across it, each key's bridge point, and a live drawing | Done |
| [6.3](#63-the-boards-modes) | The board's modes: meshed and solved by our own finite-element solver, off the audio thread | Done |
| [6.4](#64-the-strings-on-the-board) | The strings on the board: its bridges in place of the stand-in, through its modes and its statistical part above | Not started |
| [6.5](#65-hearing-the-board) | Hearing the board: its sound in stereo from the player's seat, above 1 kHz as well as below, with the strike's knock | Not started |
| [6.6](#66-sympathetic-strings) | Sympathetic strings: every string whose damper is off rings along, both ways, through the board | Not started |

*Step 6.2 was split in three while building it: describing and drawing the board, solving its modes, and putting the strings on it are each a PR's work, and each can be checked on its own.*

**Decided before building it** (for the whole milestone):
- **A hybrid board, split where the physics splits** (the owner's choice). Below about 1 kHz a piano soundboard behaves as a plate with distinct modes; above it, waves are trapped between the ribs and the board is best described by how many modes it has per hertz, not one by one (Ege and Boutillon, "Synthetic description of the piano soundboard mechanical mobility", ISMA 2010, arXiv:1210.5688; Boutillon and Ege, J. Sound Vib. 2013, arXiv:1305.3057). So below that, the board is its modes, coupled both ways to the strings every sample: the bridge's give at each key and frequency, and sympathy, come from them. Above it, the board's give and its sound come from the same description, treated statistically, as a filter. Every mode of the board coupled both ways across the whole range would be the purest, but would likely cost more than the strings; a one-way board, which never pushes back, would lose the bridge's give at each key that milestone 5's decay rests on. Full finite-element pianos run far from real time (Chabassier, Chaigne and Joly, ESAIM: M2AN 48(5), 2014).
- **The board is described as a piano maker builds it; its modes come from our own finite-element solver** (the owner's choice), as 4.3 describes the strings. The engine is standard C++ with no dependencies, so the mesher and the eigensolver are ours. Changing a board setting solves it again; taking seconds is fine (the owner's call). Shipping measured modes for each piano was ruled out: they aren't derived, and exist only for pianos someone has measured. A board from plate formulas was ruled out too: it would lose the board's real shape and average the ribs away.
- **Half the time budget still holds, for everything that rings** (the owner's choice): all strings and the board, with the pedal down, under 50% of one core, as since milestone 2. The strings alone already take 48%, so the milestone starts by making them faster (6.1), rather than raising the target, which would leave thin margins for milestone 7's room, or lowering the built-in detail, which would trade sound we have for sound we add.
- **Stereo from the player's seat** (the owner's choice). A board radiates differently in each direction, and its bass end and treble end sit apart, so from the bench the bass comes from the left and the treble from the right; mono loses much of a piano's life. Other listening positions (the audience, microphones over the lid) come with milestone 7's room. Until then the case, rim and lid aren't modelled: the board radiates as if set in a wall.
- **Each key's bridge point is derived from its strings** (the owner's choice): the board's description says how the strings lie (where the strike line is, at what angles the strings fan out, which keys cross over to the bass bridge), and each string's length from the string scale places where it meets its bridge. So the board, the strings and the stereo image always agree. Bridges drawn on their own could disagree with the strings. **Left out, for the modelling review after the MVP:** a freer description of the piano's structure, so its layout can be played with beyond what real pianos do (the owner's thought).

## 6.1 Faster strings

**What:** the strings take a fraction of the time they do now, so the board fits.

**Includes:**
- **The string modes, vectorised:** each mode's update is the same few multiply-adds, repeated for hundreds of modes, which is what a CPU's vector instructions are for. The engine is compiled today with none. The modes are laid out and updated so the compiler, or our own code, does several at once, with AVX2 where the CPU has it (chosen when the program starts) and the plain code where it doesn't. How the work is laid out is decided while building, by measurement.
- **Nothing heard changes:** the same piano, to within what the order of a sum changes; the sound-quality tests pass unchanged.

**Decided while building it:**
- **Plain standard C++, built twice** (the owner's choice): the strings' innermost loops live in one source file (`sound-engine/models/src/mode_kernel_body.inl`), written so the compiler vectorises it, and compiled once plain and once allowed AVX2. Standard C++ can't ask the CPU what it has, so the program running the engine does and says: `RenderConfig::vectorUnit`, which isn't a setting. The audio service asks through JUCE (`juce::SystemStats::hasAVX2`), for playing and for renders; the engine's tests and benchmark ask through a small header of their own (`sound-engine/test-support/pianolab/testing/cpu.hpp`). Considered: AVX2 intrinsics, which pick the instructions exactly but break the engine's standard-C++ rule and need the maths written twice, once for the fallback; a SIMD library (xsimd, Google Highway), which would be the engine's first real dependency for one loop; and C++26's `std::simd`, which MSVC doesn't have. What's checked is the speed, not how it's reached (the owner's principle): if a compiler stops vectorising the loop, the benchmark says so.
- **The two builds sound the same, sample for sample**, not just within rounding: they do the same sums in the same order, and the AVX2 build isn't allowed to fuse a multiply and an add (no `/fp:contract`), which would round differently. A test renders a passage both ways and compares every sample.
- **The modes are turned 32 at a time**, each value in its own array, so the CPU works on four vectors of 8 at once and never waits on one step of a mode before the next; a key's modes are padded to whole groups of 8. The stretch's drive on the longitudinal modes (5.3) is worked out in the same file, several samples at once.
- **Measured** (one second of all 88 keys held after full-velocity strikes, on the owner's computer): 49.7% of real time in 5.3, 39.2% plain and **33.3% with AVX2**; one string alone 0.51%, now 0.27%; the worst block, every hammer on its string at once, 74.0%, now 62.2%. Timing each part showed where the rest goes: turning the modes about a third; gathering each partial's motion for the stretch's drive nearly as much, because the modes come out sample by sample and the drive needs them partial by partial, a transpose compilers don't vectorise (four plain-C++ layouts were tried, none faster); the longitudinal modes and the per-chunk upkeep most of the rest. An explicitly vectorised transpose (intrinsics, the one exception that would need) could take that part down further, if the board needs the time (the owner's call, with the board's cost measured in 6.4).

**Acceptance checks:**
- The benchmark's 88 strings and 88 strikes take markedly less time than in 5.3 (the gain recorded in the plan), and the baseline is updated. *Done: 49.7% to 33.3%, and 74.0% to 62.2%; the baseline now names the vector unit it was measured with, and a computer without AVX2 isn't compared with it.*
- The plain path and the vectorised path render the same notes to within a sum's rounding, both tested. *Done, and exactly: the same samples.*
- The engine-correctness and sound-quality tests still pass.

## 6.2 The soundboard described and drawn

**What:** each piano has its own soundboard, described as its maker builds it, and you can see it and where every key's strings meet it. Nothing heard changes yet.

**Includes:**
- **Described as its maker builds it:** the board's outline (a few lengths and the curve of a grand's bent side, or an upright's rectangle; not a free-drawn shape), its ribs (how many, their spacing, angle and width), and how the strings lie across it (where they start, at what angles they fan out, how many keys cross over to the bass bridge). Each preset sets its whole board along with its strings, from published measurements where they exist. Where a preset's own value isn't published, it takes a typical one, and the plan says which. The board's thickness, the ribs' height, the bridges' size and the wood's stiffness and density come with 6.3, where they first matter, so no setting sits there doing nothing.
- **Each key's bridge point, derived:** from where its strings start, their angle and their length (`string.length`), so lengthening a string moves it.
- **A Soundboard panel with a live drawing** (the owner's choice): the board's settings beside a drawing of the board from above (its outline, ribs, every key's strings, both bridges and each key's bridge point) that redraws as a value changes, the strings' lengths included. Showing the board's mode shapes waits for the interactive explanations after the MVP.

**Decided while building it:**
- **One Piano picker** (the owner's choice): the Strings picker became Piano, and each preset sets the strings and the board together, since every key's bridge point depends on both; editing either makes it your own design.
- **How the board is described** (the `[soundboard]` settings, in millimetres and degrees, in the board's own plane: x across from the spine, y along the strings from the board's front edge):
  - **The outline:** the front edge (`width`), the spine (`length`), the cheek (`cheekLength`), the tail (`tailWidth`), and the bent side between the cheek and the tail, a cubic Bézier curve that leaves the cheek heading for a point (`bendX`, `bendY`) and meets the tail along it, from `tailCurve` beyond its end. Fitted to the concert grand's outline, it follows it to 5 mm (rms). An upright is the same description with the cheek the whole length and the tail the whole width: a rectangle.
  - **The ribs:** `ribs` parallel lines `ribSpacing` apart at `ribAngle`, `ribWidth` wide, centred on the board's centre of area, each running from edge to edge.
  - **How the strings lie:** each key's strings start on one straight line (their agraffes or capo bar), given where it crosses the spine (`stringStart`) and its slope (`stringStartAngle`). The bass section (the lowest `bassBridgeKeys` keys, on the bass bridge) and the treble section each give their first and last key's start along that line and their angle; the keys between are spaced evenly and their angles change evenly. Each key's bridge point is its start plus its speaking length along its angle. Anchoring the strings at their start rather than at the strike line, as first planned, keeps the hammers' strike position (a voicing setting) from moving the bridges.
- **The layout is the engine's, and the drawing shows it:** `layOutSoundboard` works out the outline, the ribs and every key's strings, and the audio service sends the layout to the web server as a `soundboard` event (with the first settings, and after any change to the board or the strings' lengths), which the web UI draws. So the drawing is what the physics will use, not a copy of it.
- **Bridge points off the board are allowed, and shown:** a key whose strings end off the board is drawn in red and named under the drawing, as is an outline that crosses itself; how such a key couples to the board is for 6.4. A cheek longer than the spine, or a tail wider than the front edge, is taken as the spine's length or the front's width.
- **Sliders, not number fields:** the board's settings use the settings panel's sliders, which send changes while dragging, so the drawing follows the hand.
- **The presets' boards:**
  - **Concert grand (Steinway D):** from Chabassier and Duruflé (INRIA RT-0425, 2012), the same report as its strings. The outline was read from their figure 2, 1.355 m wide and 1.941 m long. The 17 ribs are Boutillon and Ege's count for a Steinway D (arXiv:1210.3948), at the report's angle (35.5 degrees from the front edge) and 122 mm apart, so they span the same part of the board as the report's model, which draws 15 about 140 mm apart. The strings' layout was fitted to the bridge points the report lists for every key from C1 to B7: it follows them to 2.9 cm (rms; the report gives them to the centimetre), with every key's bridge point at least 2.7 cm inside the board.
  - **Smaller grand (Steinway B):** no source at hand describes its board, so it's the concert grand's shortened as the B's case is (2.11 m against 2.74 m), to 1.495 m, with 14 ribs at the same spacing (as many as span it alike) and the same strings' layout. Its own strings land on it, every key at least 2.7 cm inside.
  - **Upright (Nyström):** no source at hand describes its board, so it's the upright Ege, Boutillon and Rébillat measured (J. Sound Vib. 2013, arXiv:1212.2323): a rectangle 1.39 m by 0.91 m with 11 ribs about 130 mm apart, its grain 33 degrees from the long side, so its ribs, across the grain, at 57 degrees. Their cut-off corners are left out. No source gives an upright's strings' layout, so it's a typical one (the bass strings at 30 degrees crossing the treble's at -10 degrees, starting above the board), with the Nyström's strings, every key at least 3 cm inside the board. Its treble bridge then runs 32 degrees from the long side, along the grain, as a real upright's does.

**Acceptance checks:**
- Each preset's every key's bridge point lands on its own board. *Done, tested.*
- The concert grand's bridge points fall where Chabassier and Duruflé's measured strings meet theirs. *Done: within 6 cm for each of their six measured strings, tested.*
- Each key's bridge point follows its string: lengthening a string moves it by as much, along the string. *Done, tested; the sound follows in 6.4.*
- Manual: you change the board in the panel and watch the drawing follow.

## 6.3 The board's modes

**What:** the board is meshed and its modes found, with their shapes, from its description.

**Includes:**
- **The rest of its description:** its thickness and how it thins toward the edges, the ribs' height, the bridges' size, and the spruce's stiffness along and across the grain and its density (as a start, boards are 6 to 10 mm thick with ribs about 25 mm wide, Ege, Boutillon and Rébillat, J. Sound Vib. 2013, arXiv:1212.2323; Chabassier and Duruflé give a Steinway D's spruce, thicknesses and bridges).
- **Its modes, solved:** the board is meshed and its modes below about 1 kHz are found with their shapes, whenever a board setting or a string's length changes, off the audio thread, the old board playing until the new one is ready. The solver is our own (the owner's choice, made again at the start of 6.2): a banded factorization and shift-invert Lanczos, a few hundred lines of textbook numerics. Eigen with Spectra was considered: mature and much less of our own code, but the engine's first real dependency, under the Mozilla Public License, where the engine is meant to stay standard C++ and plainly MIT.

**Decided while building it:**
- **The solver is a library of its own,** `sound-engine/fem` (standard C++, depending on nothing, knowing nothing of pianos): a banded Cholesky factorization, shift-invert Lanczos with full reorthogonalisation and a fixed start (so the same board gives the same modes, bit for bit), and plates on four-node MITC4 elements (Bathe and Dvorkin, 1985), checked against plate theory's exact answers.
- **Reissner-Mindlin plate theory, not Kirchhoff's,** as Chabassier, Chaigne and Joly use: spruce shears through its thickness very easily across the grain (its rolling shear modulus, 0.039 GPa, is a three-hundredth of its stiffness along it), enough to lower a thin spruce plate's modes by several percent, and the bridges are as thick as a few bending waves are short.
- **The board as layers, point by point:** the board's spruce with its grain across the ribs, the ribs' spruce glued underneath with its grain along them, and the bridges' beech on top with its grain along them; each point's section bends about the surface where it doesn't stretch. Chabassier and Duruflé treat ribs and bridges as thicker zones of one plate; layers are as cheap and keep each wood's grain its own.
- **Clamped at the rim,** as the board's finite-element models are (Ege, Boutillon and Rébillat, J. Sound Vib. 2013, arXiv:1212.2323). A real rim lets the board's edge move a little; Ege's upright measures higher than their clamped model (its lowest mode at 114 Hz against about 80 Hz), and it gives a mode their model can't (81 Hz). Accepted for now (the owner's call): the checks are against their model of the same board, and the measured spread across pianos.
- **Solved up to the rib cutoff, derived:** where a bending wave along the grain is half a wavelength between neighbouring ribs (Boutillon and Ege, J. Sound Vib. 2013, arXiv:1212.3068), above which the ribs trap waves between them and the board is described statistically (6.4). About 1.5 kHz on the grands and 1.2 kHz on the upright, rather than the 1 kHz first planned.
- **But never above 2 kHz** (the owner's call): closer ribs raise the cutoff as the square of 1 / spacing, and the solve's cost far faster than that. The concert grand's board takes 3 s to its 1.5 kHz, 10 s with ribs 100 mm apart (2.2 kHz) and 54 s at 80 mm (3.5 kHz); the slider's 20 mm (48 kHz) would take hours. So a board whose cutoff is higher is solved to 2 kHz, every setting keeps its range, and the panel says the cutoff lies higher. Narrowing rib spacing's range, or solving to the cutoff and letting it be slow, were the other choices.
- **The mesh follows the ribs:** a grid lined up with them, with grid lines on every rib's edges (so each rib is a row of elements exactly its width), elements about an eighth of the shortest bending wave solved, kept where their centres lie on the board. Doubling the mesh's density moves the upright's lowest mode by 2%.
- **The ribs are as tall end to end.** Tapering them toward their ends, as makers scallop them, was tried first: it halved the upright's lowest mode from its source's and no source gives the taper, so it was dropped.
- **The board's new settings** (`[soundboard]`): `thickness` in the middle and `edgeThickness` at the rim (thinning over the outer half of the way in), `ribHeight`, `bridgeHeight` and `bassBridgeHeight`, `bridgeWidth`, and the spruce's `spruceDensity`, `spruceAlongGrain`, `spruceAcrossGrain`, `spruceShear` and `sprucePoisson`. Spruce's shear through its thickness and the bridges' beech aren't settings: Chabassier and Duruflé's values. The grands' boards take Chabassier and Duruflé's spruce and thicknesses (9 mm thinning to 6 mm, ribs 26 mm tall: their 9 to 35 mm on the ribs); the upright takes Ege's uniform 8 mm, ribs 20 mm tall (theirs run 15 to 25 mm) and the same spruce. The bridges, 30 mm high in the treble and 55 mm in the bass, are Ege's upright's, and fall within Chabassier and Duruflé's 29 to 69 mm for the D; 30 mm wide is typical (25 to 35 mm, Ege).
- **Off the main thread, the latest only:** the audio service solves on a worker thread of its own whenever the board or a string's length changes; a change while solving stops the solve in hand (so does stopping the audio service) and solves the latest next, and only the latest is told. A `soundboardModes` event says "solving", then what was found, and the Soundboard panel shows it under the drawing. Nothing heard depends on the board yet, so nothing playing waits for it; keeping the old board playing until the new one is ready comes with 6.4.
- **Measured** (the owner's computer, the development build): the concert grand's board solves in 3.0 s (8,633 elements, 77 modes below 1.50 kHz, the lowest at 82, 108 and 147 Hz), the smaller grand's in 1.9 s (59 modes), the upright's in 0.9 s (43 modes below 1.18 kHz, the lowest at 79, 125 and 170 Hz).

**Acceptance checks:**
- The solver finds a plain plate's modes as plate theory gives them, and a ribbed board's lowest modes and modal density within what's measured on real soundboards (sources checked while building). *Done, tested: a simply supported orthotropic plate within 2% of Kirchhoff's exact modes and a clamped square within 1% of Leissa's; the upright's three lowest modes within its source's clamped model (Ege, Boutillon and Rébillat: 71 to 84, 109 to 127 and 168 to 194 Hz across three spruces; ours 79, 125 and 170 Hz); every preset's modes per hertz from 200 Hz to 1 kHz between 0.03 and 0.07, against 0.04 to 0.06 measured (ours: 0.050 the concert grand, 0.040 the smaller grand, 0.038 the upright, which is low against its own 0.06 measured, as the clamped rim makes it).*
- Solving the concert grand's board takes seconds, and changing a board setting while playing never interrupts the sound. *Done: 3.0 s, on its own thread; the board doesn't reach the sound until 6.4.*

## 6.4 The strings on the board

**What:** each key's strings end on the board's bridges, in place of 5.1's stand-in.

**Includes:**
- **The bridges in place of the stand-in:** each key's strings push on the board at their bridge point and feel its motion there, through its modes below the rib cutoff (6.3) and its statistical give above. 5.1's stand-in bridge goes. Since each key now feels a different bridge, the decays measured in milestone 5 change; they're checked again against the same measurements. Until this step the board's own settings only redraw it (they leave the playing piano alone, so moving them costs nothing); from here they change the piano that plays.

**Acceptance checks:**
- The board's give at the bridge, from its modes and from its statistical part, is within measured bridge mobilities along the keyboard (e.g. Giordano, JASA 1998; Ege and Boutillon).
- Lengthening a string moves its bridge point in the sound too.
- Each key's decay still falls within the measured ranges milestone 5 checked against.
- Every string of every key ringing stays under half the time budget.
- Manual: you change the board in the panel and hear the piano change.

## 6.5 Hearing the board

**What:** what you hear is the board, in stereo, with the strike's knock.

**Includes:**
- **The board radiates to two ears at the player's seat:** when the board is solved, how strongly each of its modes reaches each ear is worked out once; above about 1 kHz, the statistical part's sound reaches each ear by where its bridge points lie. The output becomes stereo: the audio service plays two channels, and renders are stereo WAV files.
- **The strike's knock, from the strike itself** (the owner's choice): while the hammer is on the string, the bridge feels the string's push as it is, a short hard shove that sets the board ringing. This is the push moved here from 4.4, and with it the top keys' strike is no longer louder than their ringing. **Left out, for after the MVP:** the key hitting the keybed, and the finger hitting the key (Goebl, Bresin and Fujinaga, JASA 2014), which would need a model of the key and the keyframe. Whether the knock needs a switch is decided after the owner has heard it.
- **The analysis** reads stereo: each channel and their sum, with the note-by-note measurements on the sum, and it measures the knock (moved here from 4.1): the sound of a note's first moments that isn't its partials.

**Acceptance checks:**
- The bass sits toward one side and the treble toward the other, measured as each note's level in the two channels.
- The knock is there, measured, and its level and colour follow the board, not a setting.
- The top keys' strike no longer outweighs their ringing.
- Each note's pitch, partials and decay still pass the sound-quality tests, measured on the sum.
- Every string of every key ringing stays under half the time budget.
- Manual: you play it, and the piano sounds wide, with a body and a knock.

## 6.6 Sympathetic strings

**What:** every string whose damper is off rings along with what's played (the owner's choice).

**Includes:**
- **Every undamped string, both ways:** the board's motion at each bridge point drives every string whose damper is off, and each pushes back. So with the pedal down every string answers (the bloom); without it, the top strings, which have no dampers (2.3), ring along with everything; and a key held down answers others: hold C4 silently, strike C3, and C4 sings. Strings that have fallen silent are woken when the board drives them.
- **Strongest where the board is modal:** below about 1 kHz sympathy comes from the board's own modes; above it, through the statistical part, it's weaker and approximate, as real sympathy is weaker there too, though not absent.
- **Left out, for the modelling review after the MVP:** the duplex scale, the short string ends past the bridge that many grands leave unmuted to ring along.

**Acceptance checks:**
- A held key's strings ring when a note sharing its partials is struck, and not when none are shared; with the pedal down, a struck note sets the others ringing.
- The undamped top strings ring along without the pedal.
- Every string of every key ringing, pedal down, stays under half the time budget.
- Manual: you play with the pedal down and hear the bloom, and hear a held key answer.
