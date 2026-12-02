# piano-lab plan

This folder holds the working plan for piano-lab: what gets built, in what order, and how we know each step works. The product vision and architecture live in [docs/vision.md](../vision.md); the physics, calibration and "voiced by taste" principles live in the original project summary doc. These files turn them into small, reviewable steps.

## How we work
- **One step at a time.** Each step is small enough to review in one sitting. We stop after each one so you can check it, listen to it and approve it before the next starts.
- **Every step has acceptance checks.** These are concrete things that must be true when the step is done, automated wherever possible, so an agent can tell whether it's finished without waiting for your ears.
- **One branch and one PR per step.** The PRs are the public record of what was done and why.
- **Plans change.** When a step teaches us something, we update the plan here instead of working around it.

## Milestones

The MVP is the **all-in-one Windows desktop**: a Windows laptop (ideally a touchscreen) running piano-lab, with the touch-first web UI on the same machine and, with network mode on, on a paired phone over the local network.

| Milestone | Goal | Status |
|---|---|---|
| [0: Skeleton](milestone-0.md) | C++ sound engine and JUCE audio service: MIDI in → one sine per note → audio out, with a TypeScript web server serving the touch-first web UI, and opt-in network mode with pairing | Done |
| [1: Decay](milestone-1.md) | Damped modes, audio analysis tools for agents in Python (pitch, partials, decay; spectrogram images), with the sound-quality metric tests built on them. The string model gets a **detail** parameter from day one, and a cost-per-voice benchmark joins the gate, with the audio service's monitor reporting the share of each block's time budget used (see *Runs on modest hardware* below) | Done |
| [2: Partials](milestone-2.md) | Several modes per note: harmonic partials with levels from the strike position and the hammer's contact, high partials dying faster, and the sustain pedal | Done |
| [3: Stiffness](milestone-3.md) | Inharmonic partials from stiff strings, and stretch tuning from them | Done |
| [4: Hammer](milestone-4.md) | A felt hammer striking the moving string, simulated live, so the tone brightens with velocity; an adjustable touch from MIDI velocity to hammer speed. Settings along the keyboard become curves with an editor, and the strings are described as a piano maker chooses them (length, wire, winding), with presets. The analysis gains a constant-Q spectrogram and per-note attack measurements (rise time, brightness), since the 85 ms spectrogram blurs attacks ([1.1](milestone-1.md#11-audio-analysis-for-agents)) | In progress |
| 5: Unisons, bridge and stretching strings | Detuned string groups coupled at the bridge; the strings stretching as they swing (pitch glide, phantom partials, longitudinal modes), felt through the bridge | Not started |
| 6: Soundboard | FEM modes, sympathetic resonance, and the strike's knock with a measurement of it (moved from [4.1](milestone-4.md#41-analysis-for-attacks)) | Not started |
| 7: Room | Reverb stage | Not started |
| 8: Presets, A/B, calibration wizard | Completes the MVP | Not started |

### After the MVP (unordered)
- **mDNS discovery** (`piano.local`), so a phone finds the piano without an IP address (pairing itself is in step 0.9)
- **Distribution:** prebuilt binaries through npm (`npx piano-lab`), built in public CI with npm provenance; an "install with your AI agent" guide; no paid signing ([vision.md](../vision.md#distribution))
- **Bluetooth MIDI input**, for keyboards and apps that speak BLE-MIDI
- **One-click private hotspot:** the laptop's own Wi-Fi network for playing away from home
- **Headless appliance polish:** run as a background service, auto-start on boot, no screen needed
- **MCP server:** lets a user's own AI assistant control and voice the piano through the public web API
- **Linux and macOS builds**
- **DAW plugins:** VST3 / CLAP, AU on macOS
- **Runs on modest hardware (e.g. a Raspberry Pi 5)** through optimisation and graceful degradation: a headless box under the piano, used through network mode and pairing.
  - **Portability:** the sound engine is portable C++; the audio service runs on Linux with JUCE (ALSA/JACK); Node runs on ARM64; the web UI runs on the phone or laptop.
  - **Quality tiers** (e.g. `piano.quality = full | balanced | light`) plus **adaptive degradation:** the audio service watches the share of each block's time budget it uses, and steps down a tier *before* an underrun.
  - **Levers:** detail per string (modes, waveguide length, hammer model); a voice budget where quiet, decaying notes fall back to a cheaper model (sharing computation, never stealing notes); a cheaper soundboard and body (convolution or a smaller resonator network); sympathetic resonance and duplex strings switched off first; sample rate and block size.
  - **SIMD** (NEON, AVX) across strings or modes, with the sound engine still standard C++.
  - **A cost-per-voice benchmark** among the headless metric tests, so cost regressions fail the build.
  - **Latency measurement** ([step 0.10](milestone-0.md#010-latency-measurement), moved here): real key-to-sound and touch-to-sound latency for each audio mode and buffer size, against the 5–10 ms target, and a recommended default mode. Measured on the finished acoustic models, alongside the quality tiers.
  - **Raspberry Pi notes:** a USB audio interface or an I2S DAC HAT; a PREEMPT_RT kernel or real-time thread priority; the `performance` CPU governor; cooling.
  - **Early hooks**, so this stays cheap later: the real string model takes a *detail* parameter from the day it lands (milestone 1), and the audio service's monitor reports the share of the block-time budget used, not just underruns (milestone 1).

Only the current milestone is planned in detail. Later ones get broken down when we reach them.

## History
- **2026-11-21: stack changed from Rust to C++/JUCE + React**, and the architecture became a local backend with a web UI reachable over the local network. Steps 0.1–0.2 were first built in Rust (PRs on GitHub); their design decisions carry over, as listed in [vision.md](../vision.md#what-carries-over-from-the-rust-prototype).
- **2026-11-27: developer commands moved to npm** ([step 0.6 prelude](milestone-0.md#06-prelude-developer-commands-through-npm)). `package.json` at the root lists the tasks, each a TypeScript file under `scripts/` run directly by Node 24.15+ and type-checked by `tsc`. `build:server` and the like run one part; the plain names (`build`, `test`, `check`, ...) run every part through npm-run-all2. They load the Visual Studio environment themselves, which replaced `tools/dev-shell.ps1` and `tools/check.ps1`.
- **2026-11-27: security first, a TypeScript web server, and source-first distribution.** Nothing piano-lab handles is private, so security means keeping anyone from getting into the user's computer through it. The network-facing part moved out of C++ into a TypeScript **web server** (Fastify, TypeBox, `ws`), which runs the C++ program as a child process behind a pipe; cpp-httplib and nlohmann/json left the plan. The parts were renamed to say what they do: **sound engine**, **audio service**, **web server**, **web API** and **web UI** (folders renamed in step 0.6). The web UI became touch-first for the desktop; the network became opt-in, with pairing, after a threat-model step. Milestone 0's steps became 0.6 web server and web API, 0.7 web UI, 0.8 threat model, 0.9 network mode and pairing, 0.10 latency. Distribution will be the public source plus prebuilt binaries through npm, with no paid code signing or app stores ([vision.md](../vision.md#distribution)).
- **2026-11-29: latency measurement moved to after the MVP.** Step 0.10 joined performance tuning (*Runs on modest hardware*): there's little to measure until the acoustic models exist, and the architecture was chosen for low latency. Milestone 0 is done without it; the block-time budget share it was to report moved to milestone 1.
- **2026-11-29: the cabinet models move to Blender.** Each model is a Python script run by Blender (`npm run blender -- grand`), with its parameters, switches and checks in a Piano tab in Blender's sidebar. The script is the source of truth; the owner shows changes in a saved `.blend`, which Claude inspects and folds back into the script. The scripts keep to Blender features whose result is known from the text: no modifiers, Geometry Nodes, constraints or drivers. The short grand moved first and its three.js model was retired; the upright follows, then its three.js model goes too.
- **2026-11-29: the cabinet moves to its own repository, [piano-lab-cabinet](https://github.com/kdaquila/piano-lab-cabinet),** with its history. The cabinet was never part of the instrument: it suits any piano software, or a keyboard's own sound through its speakers. Its models, textures and design notes left `docs/hardware`, and its tools (`npm run blender`) became that repository's own (`uv run cabinet`).
- **2026-11-29: Python joins, for analysing sound.** Milestone 1's analysis tools and sound-quality metric tests are Python (numpy, scipy, matplotlib, run by uv). The rule for languages: each for its strengths, with the real-time path always C++ ([vision.md](../vision.md#technology)).
- **2026-11-30: the sustain pedal joins milestone 2.** No milestone had it: pedal messages were reported and skipped, though the dampers it lifts arrived in milestone 1. It's the last step of milestone 2, so the piano can be played legato as soon as it has a real tone; the pedal's bloom (strings ringing in sympathy) still comes with the soundboard.
- **2026-11-30: stretch tuning joins milestone 3.** Inharmonic partials make strictly equal-tempered octaves beat, so the piano is now tuned as an aural tuner would tune it, from its own inharmonicity (Rigaud, David and Daudet, JASA 2013), with strict equal temperament as a setting. It was in no milestone; tuning had been equal temperament of the fundamentals since milestone 0.
- **2026-12-02: curves and a string scale join milestone 4, and stretching strings milestone 5.** A live hammer needs to know how heavy and tight each string is, so the strings are now described as a piano maker chooses them (length, wire, winding), with tension from the tuning and inharmonicity from the strings (replacing step 3.1's fitted curve). Defaults follow real pianos, but settings may go past what's physical, for A/B/X listening. Settings that vary along the keyboard become curves with an editor, so a bend such as the bass strings' winding can be drawn. Milestone 4's steps are now 4.2 curves, 4.3 the string scale, 4.4 the hammer, 4.5 touch. The strings' stretching (pitch glide, phantom partials, longitudinal modes; Conklin, JASA 1999; Bank and Sujbert, JASA 2005) was in no milestone: it joins milestone 5, as it's felt through the bridge.
- **2026-12-01: milestone 4 planned: a live hammer and an adjustable touch.** The hammer is simulated sample by sample against the moving string while they touch (Bank, Zambon and Fontana, IEEE TASLP 2010), rather than precomputed per velocity, so a re-strike meets the string as it is. MIDI velocity sets the hammer's speed through an adjustable touch that belongs to the keyboard, not to the piano's presets; a "play soft to loud" calibration joins milestone 8's calibration wizard.
