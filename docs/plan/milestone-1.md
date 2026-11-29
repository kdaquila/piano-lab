# Milestone 1: Decay

**Goal:** notes that die away like a piano's, and the tools to check them. The sine key becomes a damped modal string with one mode: a held note rings out over tens of seconds in the bass and a second or two at the top. Agents get real ways to measure what the piano sounds like, and the build starts watching what each voice costs.

**Done when:** a held note fades away by itself, over a time that follows the keyboard, and the damper still stops it on release; agents can measure a render's pitch, partials, level and decay and see its spectrogram; the metric tests check the sound with that same analysis; and a benchmark fails the build when the string model gets slower, while the audio service reports how much of each block's time it uses.

Milestone 0's render command and headless tests are the base: this milestone measures sound properly instead of adding them.

## Steps

| Step | What | Status |
|---|---|---|
| [1.1](#11-audio-analysis-for-agents) | Audio analysis for agents: Python tools that measure a render and draw its spectrogram; sound-quality metric tests use them | Not started |
| [1.2](#12-the-damped-modal-string) | The damped modal string: notes decay by themselves, per key, with a **detail** setting from day one | Not started |
| [1.3](#13-what-a-voice-costs) | What a voice costs: a cost-per-voice benchmark in the gate, and the block-time budget share in the monitor and the web UI | Not started |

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
