# piano-lab

> **This project has moved.** It now lives in [open-grand-piano](https://github.com/kdaquila/open-grand-piano), under [`engine/`](https://github.com/kdaquila/open-grand-piano/tree/main/engine), with its full history, as the real-time engine of one open grand piano: the reference model, the FEM study, the real-time engine and the cabinet. This repository is archived and kept as the original record; its pull requests still read as they did.

A physically modelled grand piano. Strings, hammers, bridge and soundboard are simulated in real time rather than played back from samples, and its physical settings are fitted to real pianos' recordings, which are measured, never played, then voiced by ear through A/B and ABX listening tests.

The goal is a high-quality piano that's **free, for a large audience, with low friction**. A local program runs the physics, audio and MIDI, and serves a touch-first web UI on the same computer, or, if you turn on network mode, to a paired phone on your local network. See [docs/vision.md](docs/vision.md).

It's a hobby project, in early days. Today each key is a string with one mode: a pure tone that dies away like a struck note (long in the bass, short in the treble), played from a MIDI keyboard or a touch screen. The real engine at its simplest.

## Status
Working on Milestone 1, decay: notes that die away like a piano's, and the tools to measure them. See [docs/plan](docs/plan/README.md) for the roadmap and current step.

## Layout

| Folder | What's in it |
|---|---|
| `sound-engine/` | **The sound engine:** the piano's physics and real-time plumbing, in standard C++ only. Never depends on JUCE, networking or UI code (enforced by the build). |
| `sound-engine/engine-core` | Key models, the 88-key keyboard, note events and performances (what's played), offline rendering, tuning |
| `sound-engine/models` | Physical models: strings, hammers, bridge, soundboard |
| `sound-engine/fem` | Finite elements: banded matrices, the lowest eigenpairs (shift-invert Lanczos), and plates' modes, for the soundboard |
| `sound-engine/calibration` | Fitting model parameters to measurements and listening tests |
| `sound-engine/rt` | Real-time plumbing shared with the audio service, such as lock-free queues |
| `audio-service/` | **The audio service:** the C++ program that runs the engine. Audio devices, MIDI and music files through [JUCE](https://juce.com), settings and recording. It never touches the network: from step 0.6 the TypeScript web server (`web-server/`) drives it. |
| `audio-service/app` | `piano-lab-audio`, the audio service's program. Its subcommands are its roles: `run` (started by the web server) and `render` |
| `audio-service/live` | The live piano: the audio core (lock-free queues, the per-block audio work, recording), JUCE's audio and MIDI devices, and answering the web server's commands |
| `audio-service/render` | Rendering a music file to WAV with no audio device. A test and research tool, built for AI agents |
| `audio-service/music-io` | Reading MIDI and MusicXML files into the engine's music type, and writing WAV files |
| `audio-service/logging` | The audio service's log (console and file), with spdlog behind our own small interface |
| `audio-service/settings` | The audio service's settings, declared once in field tables: described for the settings layer (`piano-lab-audio schema`) and changed by name. It never reads `settings.toml` |
| `audio-service/pipe` | The service pipe's messages (JSON-RPC 2.0, one per line), read and written with Glaze |
| `web-server/` | **The web server:** TypeScript on Node. Serves the web UI and the web API on `http://localhost:4440`, keeps the settings (its settings layer is the only reader and writer of `settings.toml`), and runs the audio service, talking to it over the service pipe |
| `web-api/` | **The web API:** its TypeBox schemas, shared by the web server and the web UI |
| `web-ui/` | **The web UI:** a touch-first React app (Vite, MUI, Zustand), built to `web-ui/dist/` and served by the web server |
| `cmake/` | Build helpers: dependencies, warnings, tests, sanitizers |
| `analysis/` | **The sound analysis:** Python (numpy, scipy, matplotlib), run by uv. Measures renders note by note and draws spectrograms, for AI agents and for the sound-quality tests |
| `scripts/` | The developer tasks behind the npm commands (build, test, check, ...), in TypeScript |
| `docs/` | Vision, plan, [coding style](docs/coding-style.md), and the [user manual](docs/manual/README.md) |

## Building (Windows)

### One-time setup
You need:
- **Visual Studio 2022** (Community is fine) with the **Desktop development with C++** workload, plus the **C++ AddressSanitizer** component for the sanitizer build
- **Node.js** 24.15 or newer (the LTS release), which runs the developer commands. **CMake** 3.28 or newer, **Ninja**, and **LLVM** 23 (for clang-format and clang-tidy). With winget:

  ```powershell
  winget install --id OpenJS.NodeJS.LTS --exact
  ```
  ```powershell
  winget install --id Kitware.CMake --exact
  ```
  ```powershell
  winget install --id Ninja-build.Ninja --exact
  ```
  ```powershell
  winget install --id LLVM.LLVM --exact
  ```
  LLVM's installer may not add itself to PATH. If `clang-format --version` fails, add `C:\Program Files\LLVM\bin` to your user PATH.
- **uv**, which runs the sound analysis (Python). It fetches the Python it needs by itself, and `npm run check` uses it for the sound-quality tests:
  ```powershell
  winget install --id astral-sh.uv --exact
  ```
- Optional: an editor with **clangd**. The repo ships editor-neutral settings: `.clangd` (where the build flags are) and `.editorconfig` (line endings, whitespace). In **VS Code**, open the folder and accept the recommended extensions (clangd, CMake Tools, EditorConfig). Format-on-save is up to you: turn it on in your own settings if you like it, since `npm run check` is what enforces formatting. Visual Studio stays available as a debugger.

Then, in the repository folder, install the web server's and the web UI's packages and the developer tools that come from npm (TypeScript, Vite, Vitest, Playwright, oxlint, oxfmt, and npm-run-all2 for running every part's tasks). Packages' install scripts never run (`.npmrc`):
```powershell
npm install
```

The first build downloads the pinned C++ dependencies (JUCE, Catch2, spdlog, SPSCQueue, Glaze) into a shared cache (`%LOCALAPPDATA%\CPM`, or set `CPM_SOURCE_CACHE`), so it takes a few minutes. Later builds are quick.

### Everyday commands
Everything runs through npm, from any terminal. The commands set up the Visual Studio build environment themselves, for the programs they start, and leave your terminal as it was.

| Command | What it does |
|---|---|
| `npm run build` | Builds the dev preset (configuring first when needed) |
| `npm test` | Builds, then runs the tests |
| `npm run format` | Reformats the C++ with clang-format, the TypeScript with oxfmt, and the Python with ruff |
| `npm run lint` | Runs clang-tidy on every C++ file, oxlint on the TypeScript, and ruff and mypy on the Python |
| `npm run check` | The quality gate (below) |
| `npm start` | Builds, then runs piano-lab: the web server and the audio service, and opens the web UI (see [Playing the piano](#playing-the-piano)) |
| `npm run acceptance` | Builds, then runs the end-to-end checks against the real audio service, and the web UI's end-to-end tests in Microsoft Edge (needs a sound device; plays quiet tones) |
| `npm run start:ui` | Runs the web UI's development server on `http://localhost:5173`, which reloads on every change; start piano-lab with `npm start` first |
| `npm run render -- <file>` | Builds, then renders a music file to WAV (see [Rendering](#rendering-a-music-file-to-wav)) |
| `npm run analyze -- <file.wav>` | Measures a WAV note by note (pitches, partials, level, decay) and draws its spectrogram (see [docs/rendering.md](docs/rendering.md#measuring-a-render)) |
| `npm run references` | Fetches real pianos' recordings, the reference the piano is measured against, into `piano-lab-references` beside the repository (see [docs/rendering.md](docs/rendering.md#against-real-pianos)) |
| `npm run compare` | Builds, renders notes with the built-in settings and measures them beside the references, into `comparison/` (see [docs/rendering.md](docs/rendering.md#against-real-pianos)) |
| `npm run fit` | Builds and fits the built-in piano's tone settings, within physical bounds, to the references, into `fit/` (see [docs/rendering.md](docs/rendering.md#against-real-pianos)) |
| `npm run directivity` | Builds, works out where the piano's sound goes with its lid off and open, and draws it, into `directivity/` (see [docs/rendering.md](docs/rendering.md#against-real-pianos)) |
| `npm run benchmark` | What a voice costs: builds the sound engine's benchmark optimised, times one ringing string and all 88, and compares the cost with the stored baseline (`npm run benchmark -- --update` stores a new one, when a change makes the strings slower on purpose). The baseline is for a CPU with AVX2; on one without, the costs are shown but not compared |
| `npm run fuzz` | Builds the audio service's fuzz targets, then runs each for 5 minutes (`npm run fuzz -- <seconds> [target]` for another length or one target); see [docs/security.md](docs/security.md#fuzz-tests) |
| `npm run audit` | Checks the npm packages and the C++ dependencies for known security advisories (needs the network); run it at the start of each plan step |

Each one runs every part of the project. To run one part only, add its name: `npm run build:audio` builds just the C++ (the sound engine and the audio service), `npm run build:web` the web server and the web API (compiled to their `dist/` folders), and `npm run build:ui` the web UI. The Python has `test:analysis`, `format:analysis`, `lint:analysis` and `check:analysis`.

`build:audio` and `test:audio` take a preset after `--`: `dev` (the default: optimised, with debug info, so the piano plays in real time), `release` (optimised, without debug info), `asan` (the sound engine and its tests under AddressSanitizer, built without JUCE), or, for `build:audio` only, `benchmark` (the voice-cost benchmark, optimised) or `fuzz` (the fuzz targets). For example `npm run test:audio -- release`. Output goes to `build/<preset>/`.

### The quality check
One command runs everything: a type check of the task scripts; for the C++, formatting (checked, never changed), the build and tests, clang-tidy, the AddressSanitizer build and tests, the voice-cost benchmark against its baseline (it fails when the string model gets more than 25% slower), and a 10-second run of each fuzz target; for the web server, the web API and the web UI, formatting, the build, the tests and oxlint; for the sound analysis, formatting, ruff, mypy and the tests, including the sound-quality tests, which render with the real piano-lab and measure the result. The web UI's end-to-end tests need a sound device, so they run with `npm run acceptance`. It's the same gate for people and AI agents. It requires LLVM 23, so formatting is identical on every machine.
```powershell
npm run check
```
If it reports badly formatted files, `npm run format` fixes them.

## Playing the piano
Plug in a MIDI keyboard, then build and start the piano:
```powershell
npm start
```
That builds everything and runs `piano-lab start`: the web server, on `http://localhost:4440`, which runs the audio service and opens the web UI in your browser. It runs until you press Ctrl+C. What it opened, and any problems, are shown on the console; the audio service also logs to `logs\piano-lab-audio.log` next to `piano-lab-audio.exe`.

### The web UI
The web UI opens in your default browser at `http://localhost:4440`. Play the on-screen keyboard by touch (chords work) or with the mouse; it lights up the keys you play on your MIDI keyboard too. Tap or drag the strip of all 88 keys under it to move along the keyboard. Volume and release are above it; the gear opens the settings (audio output, MIDI inputs, tuning, network mode), and the line along the bottom shows the latest problem, opening the full log. To install it as an app with its own window, use your browser's *Install* button in the address bar.

### From a phone or tablet
With **network mode** on (Settings → Network, on the computer piano-lab runs on), phones and tablets on the same network can use the web UI too, once paired: scan the QR code that **Pair a device** shows. Read the [network mode page of the manual](docs/manual/network-mode.md) first: it covers the Windows Firewall prompt, pairing and unpairing, and what network mode means for your network's security.

### The piano-lab command
From another terminal in the repository folder, `npx` runs the `piano-lab` command:
```powershell
npx piano-lab status
```
```powershell
npx piano-lab stop
```
`npx piano-lab help` lists every command. The web API itself is described in [docs/web-api.md](docs/web-api.md); for example, `curl.exe http://localhost:4440/api/v0/status` shows the same status as JSON.

### Talking to the audio service directly
For debugging, `npm run start:audio` runs the audio service alone (the program is `.\build\dev\audio-service\app\piano-lab-audio.exe run`). It takes commands on its input, one JSON line each, the same ones the web server sends. It opens no devices until it's given its settings, so start with `settings.init` (an empty `params` means the built-in settings; the web server sends the ones in `settings.toml`):
```json
{"jsonrpc":"2.0","id":1,"method":"settings.init","params":{}}
```
Then, for example, this shows what's open:
```json
{"jsonrpc":"2.0","id":2,"method":"status"}
```

### Settings
Your settings live in `settings.toml`, next to `piano-lab-audio.exe`. The first run writes one listing every setting, commented out, with its description, range and built-in value: remove the `#` in front of a setting to change it. For example, to play through an ASIO interface from one keyboard:
```toml
[audio]
type = "ASIO"
output = "Focusrite USB ASIO"
bufferSize = 128

[midi]
inputs = ["Digital Piano"]
```
`[server]` comes first: `listen` is network mode (`"local"` or `"network"`, as the switch in the web UI sets it), and `port` is the port piano-lab listens on (4440), read only when it starts. By default the piano plays through your default audio output (Windows Audio, at 48 kHz) from every MIDI input. Device names are the ones Windows shows; the log lists what's available when a name doesn't match, and the default is used instead. Problems in the file are logged with their line, and never stop the piano.

piano-lab saves settings changed while it runs (from the app, or through the web API) back to this file, a second after the last change. So edit the file while piano-lab is stopped. If the file holds anything piano-lab didn't write, such as your own comments, it's first copied to `settings.toml.bak`. A `settings.toml.new` next to it means piano-lab stopped in the middle of a save; the next start finishes it.

## Rendering a music file to WAV
`piano-lab render` plays a MIDI file or MusicXML score (for example, exported from MuseScore) through the piano engine and writes a WAV file, with no audio device:
```powershell
npm run render -- piece.musicxml -o piece.wav
```
File names are relative to the folder you run it from. `node web-server\bin\piano-lab.js render` does the same without building first.
`npm run analyze -- piece.wav` then measures it and draws its spectrogram. See [docs/rendering.md](docs/rendering.md) for what both support and how AI agents use them.

## Security
piano-lab is built security-first: its threat model is [docs/security.md](docs/security.md). To report a vulnerability, see [SECURITY.md](SECURITY.md). piano-lab needs a current Node.js, and Node's own security fixes come with its updates, so keep it up to date.

## Contributing
This is a solo project: outside contributions and pull requests aren't accepted. Forks are very welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License
Licensed under the [MIT License](LICENSE). The audio service uses JUCE, which has its own licence terms (AGPLv3 or the JUCE licence), and its ASIO support uses Steinberg's ASIO SDK headers (the Steinberg ASIO licence or GPLv3); see [docs/vision.md](docs/vision.md#openness).
