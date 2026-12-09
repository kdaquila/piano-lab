# Rendering music to WAV

`piano-lab render` plays a music file through the piano engine and writes the sound to a WAV file, with no audio device. It's how AI agents (and tests) get the sound the piano makes, so they can measure it, and how you can hear an agent's test piece.

## Running it
`npm run render` builds the dev preset and the web server, then runs it:
```powershell
npm run render -- <input> [-o <output.wav>] [--sample-rate <hz>] [--settings <file>]
```
Paths are relative to the folder npm was run from. Once built, `node web-server\bin\piano-lab.js render` takes the same arguments. It reads the settings with the web server's settings layer, like the live piano, then runs `piano-lab-audio.exe render` and passes them on: the audio service never reads the file itself.
- **Input:** a MIDI file (`.mid`, `.midi`) or a MusicXML score (`.musicxml`, `.xml`, or compressed `.mxl`).
- **Output:** a 32-bit float, stereo WAV: what the player's left and right ears hear from the bench (see [the plan's step 6.5](plan/milestone-6.md#65-hearing-the-board)). By default it's the input's path with `.wav`, at 48 kHz.
- **Settings:** the piano sounds as it does live. It uses the piano sections (`[tuning]`, `[string]`, `[render]`) of `settings.toml` next to `piano-lab-audio.exe`, if there is one, or of the file given with `--settings` instead; the summary line says which. To try a variation without touching the owner's settings, write a small file holding only what changes (e.g. `[string]` `releaseT60 = 1.0`) and pass it with `--settings`. A `--settings` file that's missing or isn't valid TOML is an error; problems inside it are warnings, except in the device sections (`[audio]`, `[midi]`), which a render doesn't use. The sample rate is always `--sample-rate` (48 kHz by default), never the settings file.
- **Length:** the render runs until the piano falls silent after the last note, so release tails are included. It stops 30 s after the last event at most, with a warning (usually a note that's never released).
- **Reports:** everything skipped or fixed goes to stderr, one `warning:` line each, and a summary goes to stdout. The exit code is **0 when a WAV was written** (even with warnings) and **1 when nothing could be written** (bad arguments, an unreadable input or `--settings` file, an unwritable output, an output that names the input, or a render too long for one WAV file: about 6 hours at 48 kHz). A failed write never leaves a half-written file behind.
- **Deterministic:** the same input and settings always give a byte-identical file, so renders can be compared exactly. That holds whatever the CPU: the engine runs faster where it has AVX2, and sounds the same either way.
- **Any file name works**, including non-Latin ones. Events later than two hours into a piece are treated as a broken file: dropped, with a warning.

WAV files are git-ignored; don't commit renders.

## What gets played
Each file is turned into the engine's `Performance`: a list of key presses, key releases and sustain pedal moves, with times in seconds. The conversion keeps what changes the sound, and drops the rest:
- **Played:** notes, rests, chords, ties, multiple voices and staves, several parts (all on the one piano), tempo, dynamics and the sustain pedal.
- **Dropped silently:** visual-only notation (layout, beams, stems, slurs, fingering, lyrics).
- **Dropped with a warning:** notation that changes the sound but isn't supported yet: repeats and jumps (played straight through), grace notes, fermatas, ornaments, articulations, arpeggios, glissandos, hairpins, accent dynamics (sf, fp) and the sostenuto and soft pedals. One warning per kind, saying where it first appears.

**MIDI:** every channel plays the piano, and velocity maps to `velocity / 127`. Controller 64 on any channel is the sustain pedal, down at 64 and above; the sostenuto and soft pedals (66, 67) are reported and skipped.

**MusicXML pedal:** `<pedal>` markings move the sustain pedal: `start` (and `resume`) put it down, `stop` lifts it, and `change` lifts it and puts it down again 0.1 s later, so the dampers clear the old harmony. `<sound damper-pedal="…">` (`yes`, `no`, or a percentage, down from 50) wins over a marking in the same direction, as `<sound>` does for tempo and dynamics.

**MusicXML dynamics:** a note's own `dynamics` attribute wins; otherwise the latest `<sound dynamics="…">` or marking (`p`, `mf`, …) in that part. With no dynamics at all, notes play at mf. Tempo comes from `<sound tempo="…">` (quarter notes per minute) or a metronome mark, and is 120 by default.

## Writing a test piece (for agents)
Write short MusicXML: it's plain text, and the owner can open it in MuseScore to look at and play. A minimal score, two quarter notes then a chord, at ♩ = 90 and mf:
```xml
<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>1</divisions></attributes>
      <direction>
        <direction-type><dynamics><mf/></dynamics></direction-type>
        <sound tempo="90"/>
      </direction>
      <note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration></note>
      <note><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration></note>
      <note><pitch><step>G</step><octave>4</octave></pitch><duration>2</duration></note>
      <note><chord/><pitch><step>C</step><octave>5</octave></pitch><duration>2</duration></note>
    </measure>
  </part>
</score-partwise>
```
- `<divisions>` is how many duration units make a quarter note; `<duration>` counts them. With divisions 4, a sixteenth note is duration 1.
- Sharps and flats: `<alter>1</alter>` or `<alter>-1</alter>` inside `<pitch>`, after `<step>`.
- Exact loudness: `<note dynamics="80">` is 80% of forte (MIDI velocity 90 × 0.8 = 72).
- For sample-exact timing ("release after exactly 0.137 s"), write a C++ test against the engine instead: notation is the wrong tool for that.

## Measuring a render
`npm run analyze` measures a WAV file note by note, prints the measurements as JSON, and draws its spectrogram next to it:
```powershell
npm run analyze -- <file.wav> [--spectrogram <file.png> | --no-spectrogram]
```
Paths are relative to the folder npm was run from. It's Python (`analysis/`), run by uv in its own locked environment; the first run installs it. See [vision.md](vision.md#technology) for why Python.
- **Stereo:** the measurements below are of the two ears' sum, halved (their mean), so a sound alike in both ears measures as it does in either; each note also gives each ear's own level (`leftDb`, `rightDb`, over its first second), for where it sits between them. A mono file is heard alike in both.
- **Notes:** each onset (a single note or a chord) and what sounds until the next. Onsets are found within 5 ms, late rather than early; notes quieter than about -55 dB may be missed, and a re-strike that changes neither pitch nor level isn't heard as one. For sample-exact timing, write a C++ test instead.
- **Pitches:** the notes each onset started, with the nearest equal-tempered name (A4 = 440 Hz) and cents from it: for a single note, how far the stretch tuning puts it from equal temperament (at a tuning pitch other than 440 Hz, the cents include that difference too). Partials still ringing from before don't count, so a chord over a held bass note is named for itself. A note an octave or a twelfth above another one struck with it is heard as its overtone. A note's overtones are found where a stiff string's partials would be, so a piano's sharp upper partials still count as one note.
- **Inharmonicity:** each pitch's inharmonicity coefficient B, fitted to its overtones by the stiff-string law (partial n at n f0 sqrt(1 + B n^2)). It's null when a note has fewer than two overtones to fit, as the top keys do. Harmonic partials measure 0. Where two peaks sit at the same partial, the stronger is taken: played hard, a bass note has faint phantom partials a few hertz from its own.
- **Partials:** every spectral peak within 60 dB of the loudest, measured from 20 ms after the onset over up to 1 s: frequency to about 0.01 Hz, amplitude to about 0.1 dB. At most the 40 loudest, listed lowest first. Each has its own T60 over the note (`t60`, from the first decay stage of its own level; `null` when it holds steady or the note is too short), and how often it beats (`beatHz`, when a key's strings tuned apart make it swell and fade by at least 1 dB rms, from 0.2 to 12 Hz; `null` otherwise), measured at exactly its frequency over windows long enough to keep its neighbours out (4.5 periods of the spacing to the nearest one, at least 50 ms).
- **Level and decay:** levels are in dB where a full-scale sine is 0 dB, so a sine of amplitude A measures 20·log10(A). Decay is one straight-line stage (in dB), or up to three where the level clearly bends (a struck unison's first fall, its aftersound, then the damper); each has its slope and T60, or `null` when it isn't falling. A built-in unison's aftersound beats so slowly (once every few seconds) that the bend before it may not stand out from the beats, and the note shows as one stage: fit lines over chosen stretches of the level to compare.
- **Attack:** how each note starts, for the hammer.
  - `riseTime`: seconds from 10% to 90% of the note's peak (as amplitude), from a level measured over whole periods of the note, at least 5 ms. A rise shorter than about that reads as about 0.8 of it; a rise so slow that its onset is found more than 20 ms late reads short. The level there was before the onset is taken away, so a note over a ringing one is measured roughly for itself. `null` when there's nothing before the note to measure against (e.g. a note at 0 s).
  - `brightness`: the spectral centroid as a multiple of the note's lowest pitch (1 for a pure sine, higher is brighter), every 10 ms from the onset for 100 ms, as `[seconds after the onset, centroid]` pairs. Each is measured over four periods of the note, so a bass note's values are smoothed over up to 150 ms. Partials still ringing from earlier notes count too: compare notes played on their own.
- **Knock:** what of a note's first moments isn't its partials: the board's answer to the strike's shove (`knock`). Over 30 ms from the strike, each partial is fitted away as a sinusoid at its measured frequency whose amplitude may change along a parabola, so even one falling 60 dB in a tenth of a second leaves almost nothing; what's left is the knock. `db` is its level, as a sine of the same power reads, and `centroidHz` its colour, its spectral centroid. Partials still ringing from before are fitted away too, the loudest 40 in all. In the bass, where partials sit closer than 30 ms can tell apart (about 33 Hz), the fit takes some of the knock with them.
- **Spectrogram:** a PNG (1600 by 1000 pixels) of the spectrum over time, above the level curve, with each onset, its pitches and its decay stages marked. It's constant-Q: each quarter octave has its own window, 34 periods of its lowest frequency long (between 1 ms and 0.4 s), so every partial is a line of the same width in semitones and notes a semitone apart stay apart. Onsets are sharp in the treble (about 6 ms at 6 kHz) and blur more lower down (about 50 ms at 700 Hz, 0.4 s below 85 Hz), where telling A0's partials apart needs it. By default it's the WAV's path with `.spectrogram.png`. Spectrograms are git-ignored.

## Against real pianos
Real pianos' recordings are the reference the piano is measured against ([milestone 7](plan/milestone-7.md)). They're measured, never played, and never committed: they live in a cache beside the repository, `piano-lab-references` (so every worktree beside it shares one).
```powershell
npm run references
npm run compare -- [-o <folder>]
npm run fit -- [-o <folder>] [--budget <renders>] [--sensitivity | --grid <knob> <knob>]
npm run directivity -- [-o <folder>]
```
- **`npm run references`** fetches them: every minor third from A0 to C8, from Iowa's Steinway B at pp, mf and ff, and from bitKlavier's Steinway D through its Piano Bar microphones at layers 4, 8 and 14 of 16 (about 0.95 GB), and its binaural head at the pianist's seat for the compared notes at mf and ff. A second run fetches nothing. Iowa didn't publish A0 at pp or mf. `--cache <folder>` keeps them elsewhere.
- **`npm run compare`** renders A1, A2, A3, C4, A4, A5 and A6 at each loudness with piano-lab's built-in settings (MIDI velocity 28, 60 and 108, the middles of bitKlavier's layers), measures them and the recordings the same way, and writes `comparison.md` (a line per measurement: ours, each Steinway's, the range, and whether ours is outside it, then where each compared note's partials lose their energy, beside what they were measured to lose at mf), `comparison.json` and `losses.json` (every key's breakdown) into `comparison/`, or the folder `-o` names.
- **Where the energy goes:** `piano-lab losses [--settings <file>]` prints, as JSON, each key's first 8 partials taken apart, in dB/s: what one of its strings loses alone to the air, to its steel's viscoelasticity, to the heat flowing across the bent wire and to the bridge, and what its strings lose struck together, moving as one (the first stage of a unison's decay; detuned strings drift apart after it, into the aftersound). It's the physics behind each partial's decay, with no render (step 7.3).
- **Where the sound goes:** `piano-lab directivity [--settings <file>]` prints, as JSON, how strongly the piano sends each octave band (63 Hz to 8 kHz) in each direction 20 m out, every 10 degrees round and in ten bands of 18 degrees up and down: each direction's level against the band's average, in dB, and the band's power, from its board round its rim and off its lid as the settings set it (step 8.3). Azimuth 0 points to the treble side, 90 to the tail, 270 to the player. `npm run directivity -- [-o <folder>]` works it out with the lid off and on the full stick and writes `directivity.json` and `directivity.png`, each band drawn from above and from the player, into `directivity/` or the folder `-o` names.
- **What's measured,** from each note's onset: each partial's level against the fundamental's, from 50 to 350 ms (`balance n`, for partials 2 to 6); the spectral centroid, from half the fundamental to 20 kHz, over the fundamental, from 20 to 120 ms and from 1 to 1.1 s (`brightness early` and `late`); each partial's decay over its first three seconds, from 0.1 s, in dB/s (`decay n`, for partials 1 to 8 within 45 dB of the loudest): a line fitted to its level averaged as power over half a second (so from 0.35 to 2.85 s), which smooths a unison's beats away, and stopped 10 dB above the recording's noise at that frequency (the quieter of the second before the note and the recording's last second), with at least a second to fit or no rate; how loud its first second is against middle C's at the same loudness, as each reference's fixed microphones tell it (`level`, for every compared note but middle C); and against the binaural head, how much louder the left ear hears the first second than the right (`lean`). Levels are only compared as differences: each recording's microphones set its own level. The partials are found up the series from the fundamental, within 50 cents of equal temperament, each near where the spacing of those below puts it, up to 10 kHz.
- **The range:** the two Steinways' values, widened by 3 dB for levels (`balance` and `level`) and the lean, by a factor of 1.2 for brightness, and by 30% (at least 1 dB/s) for decay rates.
- **`npm run fit`** fits the built-in piano's tone settings to the references (step 7.5). Each hammer curve but the felt's loss (strike position, mass, felt stiffness and exponent; the loss moves nothing the comparison measures) is fitted as its built-in curve times a smooth ratio along the keyboard (the exponent, plus a smooth difference): in logarithms, a level, a tilt and a bend over the compared notes, held flat beyond them, where no reference judges it. The board's loss factor and the rim's depth are fitted as one value each. The unisons' detune isn't fitted: it's the owner's choice. Each stays within physical bounds around its built-in value, at every key: mass within a factor of 1.4, felt stiffness 4, strike position 1.3, the exponent within 0.5; the loss factor 0.01 to 0.04, the rim 100 to 350 mm. Each try renders the compared notes (about 7 s) and is scored as how far its measurements land outside the references' range, in margins (3 dB, a factor of 1.2, or the decay's), summed; a measurement ours misses counts 2. It measures the references once into `references.json`, moves one setting at a time up and down, keeping what scores better and halving the steps when nothing moves, and writes `fitted.toml` (the settings found, ready for `--settings`), `fitted.json` and every try in `trials.jsonl`, into `fit/` or the folder `-o` names. `--budget` caps the renders (600).
- **What each setting moves:** `npm run fit -- --sensitivity` steps each of the fit's settings down and up from the built-in piano, alone, and writes `sensitivity.md`: how far each kind of measurement moves, in margins, and the pairs of settings whose effects point nearly the same way (a cosine beyond 0.8), which the fit can't tell apart from these measurements; `sensitivity.json` has every measurement's move.
- **Telling two settings apart:** `npm run fit -- --grid hammer.feltStiffness.level hammer.feltExponent.level` scores a 5 by 5 grid of two of the fit's settings (a curve's `level`, `tilt` or `bend`, or `soundboard.lossFactor` or `soundboard.rimDepth`), two steps either side of the built-in piano, the rest held, and writes `grid.md` with the best value of the second for each of the first. Where the scores rise every way from one low, the measurements tell the two apart; where they lie low along a valley, they pin only a mix of them (step 7.6).
- **The sound-quality tests** check each of these for each compared note and loudness (`analysis/tests/test_references.py`), skipped without the references. The measurements ours misses are listed in `analysis/tests/reference_gaps.txt`, the work list for steps 7.2 to 7.6: each is expected to fail, and fails once it passes until it's taken off the list.

## Where it lives
- `sound-engine/engine-core`: the `Performance` type, its validation, and rendering until silent
- `audio-service/music-io`: the MIDI and MusicXML readers and the WAV writer
- `analysis/`: the measurements (`pianolab_analysis/measure.py`, `attack.py` for attacks and `knock.py` for the knock), the report and spectrogram, the references (`references.py`) the comparison (`compare.py`), the fit (`fit.py`) and the directivity's drawing (`directivity.py`), and their tests
- `web-server/src/settings`: reading `settings.toml` (the settings layer); `web-server/src/commands.ts`: the `piano-lab render`, `piano-lab losses` and `piano-lab directivity` commands, which pass the settings on
- `audio-service/render`: the rendering pipeline, run as `piano-lab-audio render`, the losses table, run as `piano-lab-audio losses` (from `lossesTable`, sound-engine/models/piano_key.hpp), and the directivity, run as `piano-lab-audio directivity` (from `directivityOf`, sound-engine/models/directivity.hpp)

The decisions behind it are in [the plan, step 0.3](plan/milestone-0.md#03-offline-render-to-wav).
