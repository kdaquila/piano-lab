# Milestone 1: Decay

**Goal:** notes that die away like a piano's, and the tools to check them. The sine key becomes a damped modal string with one mode: a held note rings out over tens of seconds in the bass and a second or two at the top. Agents get real ways to measure what the piano sounds like, and the build starts watching what each voice costs.

**Done when:** a held note fades away by itself, over a time that follows the keyboard, and the damper still stops it on release; agents can measure a render's pitch, partials, level and decay and see its spectrogram; the metric tests check the sound with that same analysis; and a benchmark fails the build when the string model gets slower, while the audio service reports how much of each block's time it uses.

Milestone 0's render command and headless tests are the base: this milestone measures sound properly instead of adding them.

## Steps

| Step | What | Status |
|---|---|---|
| [1.1](#11-audio-analysis-for-agents) | Audio analysis for agents: Python tools that measure a render and draw its spectrogram; sound-quality metric tests use them | Done ([#27](https://github.com/kdaquila/piano-lab/pull/27)) |
| [1.2](#12-the-damped-modal-string) | The damped modal string: notes decay by themselves, per key, with a **detail** setting from day one | Done ([#29](https://github.com/kdaquila/piano-lab/pull/29)) |
| [1.3](#13-what-a-voice-costs) | What a voice costs: a cost-per-voice benchmark in the gate, and the block-time budget share in the monitor and the web UI | Done ([#32](https://github.com/kdaquila/piano-lab/pull/32)) |

## Languages, decided for this milestone
piano-lab uses each of its three languages for its strengths ([vision](../vision.md#technology)): C++ for everything on the real-time path, TypeScript for the network and the web UI, and **Python for analysing sound offline**, where numpy, scipy and matplotlib do well what would be a struggle in C++. So:
- **Measuring sound is Python, and there's one copy of each measurement.** The analysis agents use is the same code the sound-quality tests use.
- **Engine-correctness tests stay in C++**, inside the engine: exact sample timing, no allocation while rendering, determinism, click-free re-strikes, settings validation. They're about the code, not the sound.
- **The benchmark is C++**: it times the real-time code itself.

## 1.1 Audio analysis for agents

**What:** Python tools that measure what a render sounds like, and the sound-quality metric tests built on them.

**Includes:**
- **`analysis/`**, a uv project (`pyproject.toml` plus `uv.lock`, every dependency pinned exactly): numpy, scipy, matplotlib and pytest. uv fetches the right Python itself.
- **Measurements of a WAV:** onsets, the pitch of each note, its partials (frequency and level), the level over time, and decay (T60, from the fitted slope of the level in dB).
- **Spectrogram images** (PNG), with a log frequency axis and the notes marked, sized for an agent to read.
- **One command for agents:** `npm run analyze -- <file.wav>` prints the measurements as JSON and writes the spectrogram next to the WAV. Documented in `docs/rendering.md`, next to rendering.
- **Sound-quality metric tests** (pytest): render a test piece with `piano-lab render`, analyse it, and check the result (pitch of A0, A4 and C8; loudness follows velocity; release falls below −90 dB). They join `npm test` and `npm run check`; the C++ tests that checked the same things the simple way are removed, so nothing is measured twice.
- **The gate names what's missing:** without uv, `npm run check` says so and how to install it, instead of failing obscurely. The README's setup lists uv.

**Acceptance checks:**
- The analysis is tested on synthetic signals with known answers: a sine of known pitch, a sum of partials, an exponential decay of known T60, onsets at known times
- The sound-quality tests pass on the sine piano, and fail when a pitch or level is deliberately wrong
- `npm run analyze` on a render prints the measurements and writes a spectrogram an agent can read
- `npm run check` without uv on the PATH stops with a clear message

**Decided while building it:**
- **Python 3.15, and the analysis is a package** (`pianolab_analysis`, built by uv's own `uv_build`), so `uv run piano-lab-analyze` works from any folder. The dev tools are ruff (format and lint) and mypy (strict), run by `format:analysis`, `lint:analysis` and `check:analysis`, like the other parts.
- **Onsets: compressed spectral flux with 85 ms frames, compared against each bin's neighbours a frame earlier** (SuperFlux, Böck and Widmer 2013), and a bin must grow by about 3 dB to count. Shorter frames or plain flux took a held A0's beating harmonics, or a damper's release, for new notes. Onsets are found within 5 ms, late rather than early, which is plenty for analysis: exact timing stays a C++ engine test.
- **A note's pitches come from the partials it started.** Each partial is compared with the same stretch just before the onset; one that changed far more than the ringing ones did is new. Without this, a chord over a held bass note was named for the bass note, since the chord's tones sit on its overtones.
- **Levels are in dB where a full-scale sine is 0 dB,** so amplitude and level read the same; partials use a Blackman-Harris window (its leakage stays below the 60 dB range) and zero-padding, for about 0.01 Hz and 0.1 dB.
- **Decay is one or two straight-line stages,** chosen by fitting two lines at every split point at once. Two stages cover a held note and its release now, and a piano's double decay later.
- **The sound-quality tests play the real piano-lab:** `analysis/tests/test_sound.py` writes short MusicXML scores, renders them with `piano-lab render` and the built-in settings (never the user's `settings.toml`), and measures them. They check every key's pitch to a tenth of a cent (A0, C4, A4, C8), the tuning reference, loudness following velocity, a full strike not clipping, the damper's release time and that the render ends silent, and that notes start when played. The npm task builds piano-lab and passes its path, so they never skip in the gate. A 0.4-cent mistuning fails them.
- **What moved out of C++:** the sine tests for pitch, every key's pitch, loudness, velocity and the release's fall. The C++ keeps what's about the engine's code: exact timing, clicks, determinism, a released key going silent, and the live settings changes (which still measure a frequency and a peak, as the simplest way to see a setting took effect).
- **The spectrogram uses one 85 ms window for every frequency.** It separates A0's harmonics, but blurs every onset by about 85 ms into a broad vertical band, and draws a low note as a thick line with faint skirts (window leakage, visible because the colour scale goes 90 dB deep). The measurements don't share this: partials use their own 1 s low-leakage window. Good enough for decay (step 1.2); attacks need more, so a constant-Q spectrogram (the window shrinking as frequency rises: lines of even width in semitones, onsets sharp in the treble) and per-note attack measurements come with milestone 4, the hammer.
- **Found: several keys struck hard together clip.** Each sine key peaks at `sine.gain` (0.25), and nothing limits the sum, so six at full velocity reach about +2.4 dB. One key never clips, and that's what the test checks.

## 1.2 The damped modal string

**What:** the sine key becomes a damped modal string: one mode for now, which rings out by itself while the key is held.

**Includes:**
- **The modal string model** replaces the sine key: each mode is a damped resonator with its own frequency, amplitude and decay. Strike, release, render-add and silence work as before, with the same click-free re-strike and settings changes.
- **A detail setting from day one:** how many modes each string has. Only 1 is allowed in this milestone; milestone 2 raises it. It's the main lever for the quality tiers later ([plan](README.md#after-the-mvp-unordered)).
- **Decay that follows the keyboard:** the held-note T60 set at the bottom and top of the keyboard and spread between them (long in the bass, short in the treble), plus the damper's T60 on release.
- **Settings:** the `[sine]` section becomes the string's section, with its old settings carried over where they still mean the same thing. An old `[sine]` section in a user's `settings.toml` is reported, as any unknown section is.

**Acceptance checks:**
- A held note's T60, measured by the 1.1 analysis, matches its setting within a few percent, at the bottom, middle and top of the keyboard
- The damper stops a note in its release time; a held note keeps sounding as long as it's audible
- The engine-correctness tests still pass: exact timing, no allocation, determinism, click-free re-strikes and settings changes
- Manual: you play it, and it sounds like a struck note rather than an organ

**Decided while building it:**
- **No dampers on the top keys, as on a grand** (the owner's choice). `string.highestDamper` is the MIDI note of the highest damped key, F#6 (90) by default, so G6–C8 ring out at their own pace when released; 108 damps every key. Makers draw this line in different places, and no single count is standard, so F#6 is a reasonable starting point, not a measurement.
- **Each mode is a point turning on the unit circle** (one complex multiply a sample), put back on the circle once a block against rounding drift: an exact pitch, and a waveform that starts at zero, so a strike never jumps. The string's level decays by a constant factor each sample, and the heard level glides to it with the attack's 5 ms T60 (the hammer replaces that in milestone 4). Modes sit in a fixed-size array (`maxModes`, 1 for now), so nothing allocates.
- **Held-note decay: 30 s at A0 and 1 s at C8 by default** (`string.decayT60Low`, `string.decayT60High`), spread evenly on a log scale, so middle C rings about 6.5 s and A4 about 4.6 s. These are a starting point for voicing by ear, not a copy of any piano.
- **Released, a damped string dies at the damper's pace (`string.releaseT60`), or its own if that's faster.** An undamped one keeps its own pace, and stops being rendered once silent, like any released key. A held string that has died away below the silence threshold stops too, so its level never decays on into slow denormal numbers.
- **The settings are counts where they're whole:** `highestDamper` and `detail` are whole numbers, since the settings layer's whole numbers are never negative.
- **What the tests check:** in C++, the decay times along the keyboard, a held note falling at its rate, releasing an undamped key changing nothing at all (byte for byte), every key damped when `highestDamper` is 108, and the new settings' ranges. In Python, on real renders: each held T60 within 3% at A0, A2, A4, C6 and C8, the damper's release time, and G6 and above ringing on undamped while F#6 is damped.

## 1.3 What a voice costs

**What:** keep the string model's cost visible from now on.

**Includes:**
- **A cost-per-voice benchmark:** the time to render one second of one ringing string, and of all 88 together, at 48 kHz. It runs in the gate, which fails when the cost rises past a stored baseline by more than a set margin.
- **The block-time budget share** (moved from [step 0.10](milestone-0.md#010-latency-measurement)): the audio service measures how long each audio callback takes against the block's length, and reports the recent peak and average alongside underruns.
- **Shown in the web UI** next to the audio status, and in the web API's status.

**Acceptance checks:**
- The benchmark is repeatable enough to gate on (its spread over repeated runs is well inside the margin), and fails when a deliberate slowdown is planted
- The budget share stays in the low percent playing one note, and rises with more notes
- The web UI shows it, by touch on the laptop and on a paired phone

**Decided while building it:**
- **The benchmark times relative cost, not just time.** `sound-engine/benchmark` renders one second of A4 held, and of all 88 keys held, through the real `render` in 480-sample blocks, and times a bare loop of the same arithmetic (a point turning on the unit circle, one per mode, one at a time like the keys, so the compiler can't vectorise it and make the ratio depend on the CPU's vector width) in the same run. The gate compares the ratio of the two with `sound-engine/benchmark/baseline.json`. Times alone changed by more than half between runs on the same laptop (power plan, heat, other work); the ratio stays within about 1%. Runs of the case and its reference take turns, 31 of each, and the fastest of each counts, so a busy stretch falls on both. Considered: Google Benchmark (a dependency, and still raw times), and a time baseline per machine (fails whenever the laptop is on battery).
- **The gate fails at 25% over the baseline.** Six benchmarks running at once still stayed within 2%; doing each mode's work twice fails it (+38% for one string, +54% for 88). The baseline is stored from the owner's laptop; another CPU may need its own (`--update`) before the gate means anything there. A change that makes the strings slower on purpose (milestone 2's partials) stores a new baseline with `npm run benchmark -- --update` in the same PR, so the review sees the cost. It builds in its own `benchmark` preset (optimised, no JUCE, no tests), so it adds a few seconds to the gate.
- **What it costs today:** all 88 strings ringing take about 1.9% of one core in real time (19 ms per second), one string about 0.03%.
- **The load is the share of each audio block's time spent rendering it,** measured where late blocks already were (the audio callback, around everything it does). The audio thread raises the busiest block's share and adds up the time spent and the time the blocks last, in atomics; once a second the main thread takes them and sends a `load` event (`peak`, `average`), and keeps it for `status` (the web API's `audio.load`, and `piano-lab status`).
- **The load is the running build's.** `npm start` runs the dev build, which was then debug and unoptimised, rendering about 15 times slower than the optimised one: 88 held strings showed about 27% there, against 1.8% in the benchmark. (From step 2.1 the dev build is optimised.)
- **The web UI shows "Load 4%" as a chip by the Ready chip** (the owner's choice), at its busiest over the last second: amber above 50%, red above 80%. It shows only while the audio service runs, and isn't announced by screen readers, since it changes every second.
