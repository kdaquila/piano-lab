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
| [6.2](#62-the-soundboard) | The soundboard: described as its maker builds it, drawn live, its modes solved, and its bridges in place of the stand-in | Not started |
| [6.3](#63-hearing-the-board) | Hearing the board: its sound in stereo from the player's seat, above 1 kHz as well as below, with the strike's knock | Not started |
| [6.4](#64-sympathetic-strings) | Sympathetic strings: every string whose damper is off rings along, both ways, through the board | Not started |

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
- **Measured** (one second of all 88 keys held after full-velocity strikes, on the owner's computer): 49.7% of real time in 5.3, 39.2% plain and **33.3% with AVX2**; one string alone 0.51%, now 0.27%; the worst block, every hammer on its string at once, 74.0%, now 62.2%. Timing each part showed where the rest goes: turning the modes about a third; gathering each partial's motion for the stretch's drive nearly as much, because the modes come out sample by sample and the drive needs them partial by partial, a transpose compilers don't vectorise (four plain-C++ layouts were tried, none faster); the longitudinal modes and the per-chunk upkeep most of the rest. An explicitly vectorised transpose (intrinsics, the one exception that would need) could take that part down further, if the board needs the time (the owner's call, with the board's cost measured in 6.2).

**Acceptance checks:**
- The benchmark's 88 strings and 88 strikes take markedly less time than in 5.3 (the gain recorded in the plan), and the baseline is updated. *Done: 49.7% to 33.3%, and 74.0% to 62.2%; the baseline now names the vector unit it was measured with, and a computer without AVX2 isn't compared with it.*
- The plain path and the vectorised path render the same notes to within a sum's rounding, both tested. *Done, and exactly: the same samples.*
- The engine-correctness and sound-quality tests still pass.

## 6.2 The soundboard

**What:** each piano has its own soundboard, and its strings end on its bridges.

**Includes:**
- **Described as its maker builds it:** the board's outline (a few lengths and the curve of a grand's bent side, or an upright's rectangle; not a free-drawn shape), its thickness and how it thins toward the edges, its ribs (how many, their spacing, width and height), the spruce's stiffness along and across the grain and its density, and how the strings lie across it (the strike line, the strings' angles, how many keys cross over to the bass bridge). Each preset sets its whole board along with its strings, from published measurements where they exist (read while building; as a start, boards are 6 to 10 mm thick with ribs 10 to 18 cm apart and about 25 mm wide, Ege, Boutillon and Rébillat, J. Sound Vib. 2013, arXiv:1212.2323, and a Steinway D has 17 ribs, Boutillon and Ege, arXiv:1210.3948). Where a preset's own value isn't published, it takes a typical one, and the plan says which.
- **A Soundboard panel with a live drawing** (the owner's choice): the board's settings as number fields beside a drawing of the board from above (its outline, ribs, both bridges and each key's bridge point) that redraws as a value changes. Showing the board's mode shapes waits for the interactive explanations after the MVP.
- **Its modes, solved:** the board is meshed and its modes below about 1 kHz are found with their shapes, whenever a board setting or a string's length changes, off the audio thread, the old board playing until the new one is ready.
- **The bridges in place of the stand-in:** each key's strings push on the board at their bridge point and feel its motion there, through its modes below about 1 kHz and its statistical give above. 5.1's stand-in bridge goes. Since each key now feels a different bridge, the decays measured in milestone 5 change; they're checked again against the same measurements.

**Acceptance checks:**
- The solver finds a plain plate's modes as plate theory gives them, and a ribbed board's lowest modes and modal density within what's measured on real soundboards (sources checked while building).
- The board's give at the bridge, from its modes and from its statistical part, is within measured bridge mobilities along the keyboard (e.g. Giordano, JASA 1998; Ege and Boutillon).
- Each key's bridge point follows its string: lengthening a string moves it, in the drawing and in the sound.
- Each key's decay still falls within the measured ranges milestone 5 checked against.
- Solving the concert grand's board takes seconds, and changing a board setting while playing never interrupts the sound.
- Every string of every key ringing stays under half the time budget.
- Manual: you change the board in the panel, watch the drawing follow, and hear the piano change.

## 6.3 Hearing the board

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

## 6.4 Sympathetic strings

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
