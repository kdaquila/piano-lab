# The piano-lab web API, v0

piano-lab's web API is how every client talks to the piano, piano-lab's own web UI included. It's public and versioned, and written for other people's frontends, scripts and AI tools. Its schemas live in [`web-api/`](../web-api/src) as TypeBox definitions; this page describes them in prose.

- **Where:** `http://localhost:4440`, while piano-lab runs (`npm start`, or `piano-lab start`). It answers on this computer only, unless network mode is on (`[server] listen = "network"`): then devices on the network reach it at this computer's address too, e.g. `http://192.168.1.23:4440`, once paired. piano-lab's own web UI is served from the same address, at `/`.
- **Two halves:** JSON over HTTP for everything that waits for its own answer, and one WebSocket for live traffic (notes, live setting changes, and events sent to every client).
- **Version:** every path starts with `/api/v0`. A breaking change gets a new version, `/api/v1`, and both can be served side by side. v0 may still change while piano-lab is in its first milestones.

## Ground rules
- **Requests must be addressed to `localhost`**, `127.0.0.1` or `[::1]` (the `Host` header), or in network mode to one of this computer's own IP addresses, never a name. Anything else is refused with 403, so a website can't reach piano-lab by pointing its own name at this computer (DNS rebinding).
- **Devices on the network pair first** (see [Pairing](#pairing)). Clients on this computer (connecting from `127.0.0.1` or `::1`) never need to. Any other client gets only the web UI's files and `POST /api/v0/pairing/pair` until it has paired: every other request, the WebSocket included, gets a 401 `not-paired`. A paired device sends its token with every request, and may do everything a client on this computer may, except decide who gets in: network mode (the `server.*` settings), pairing codes, and listing and unpairing devices are for this computer only (403 `forbidden`).
- **Pages from other websites are refused.** A `POST`, or a WebSocket handshake, whose `Origin` isn't one of piano-lab's own pages gets a 403. Scripts and command-line tools send no `Origin`, and aren't affected.
- **Bodies are JSON.** A `POST` with a body must send `Content-Type: application/json`; anything else gets a 415. Bodies and WebSocket messages are at most 1 MiB. A `POST` that takes nothing (stop, and starting or stopping a recording) takes no body, or `{}`.
- **Input is checked before anything runs:** unknown fields, wrong types and oversized values are refused with a message saying where.

## Errors
Every failed request answers with the same shape, and an HTTP status that matches its `code`:
```json
{ "error": { "code": "refused", "message": "string.gain: 7 is outside 0-1" } }
```

| `code` | Status | Meaning |
|---|---|---|
| `invalid-request` | 400 | The request doesn't match the API; the message says where |
| `not-paired` | 401 | From a device on the network that hasn't paired |
| `forbidden` | 403 | Refused by the ground rules above (`Host` or `Origin`), or for this computer only |
| `wrong-code` | 403 | A pairing code that isn't right, or has expired or been used |
| `pairing-locked` | 403 | Pairing is locked after 10 wrong codes, until a new code is shown |
| `not-found` | 404 | No such path, or not with this method |
| `too-large` | 413 | The body is over 1 MiB |
| `unsupported-media-type` | 415 | A body that isn't `application/json` |
| `refused` | 422 | Well-formed, but the piano refused it, e.g. a setting out of range, or stopping a recording when none is running |
| `unavailable` | 503 | The audio service isn't running right now (it's starting, or restarting after a problem), or isn't keeping up with what it's sent |
| `timeout` | 504 | The audio service didn't answer in time |
| `internal` | 500 | Something went wrong inside piano-lab |

## Requests (HTTP)

### `GET /api/v0/status`
What's running.
```json
{
  "version": "0.1.0",
  "audioService": "running",
  "audio": {
    "audioType": "Windows Audio",
    "audioOutput": "Speakers",
    "sampleRate": 48000,
    "bufferSize": 480,
    "midiInputs": ["Digital Piano"],
    "recording": false,
    "lateBlocks": 0,
    "driverXruns": 0,
    "load": { "peak": 0.04, "average": 0.02 }
  }
}
```
- `audioService` is `starting`, `running`, `restarting` (it stopped unexpectedly and is being started again) or `stopping`.
- `audio` is `null` unless the audio service is `running` and answers; `null` while it's `running` means it didn't answer in time. Its `audioType` and `audioOutput` are empty when no output is open.
- `lateBlocks` counts the blocks the piano took longer to render than they last, since the audio device opened: each is almost certainly an audible glitch. `driverXruns` is the audio driver's own count, left out when the driver doesn't keep one.
- `load` is how much of the audio blocks' time the piano took to render over the last second: `peak` for the busiest block, `average` over them all. 1 is all of it, and more means late blocks; both are 0 when no output is open.

### `POST /api/v0/stop`
Stops piano-lab: the audio service stops, any settings change not yet saved is saved, then the web server stops. Answers `202` with `{}` before stopping.

### `GET /api/v0/devices`
The audio outputs, by kind of device, and the MIDI inputs, as the system names them.
```json
{
  "audio": [
    { "type": "Windows Audio", "outputs": ["Speakers"] },
    { "type": "ASIO", "outputs": ["Focusrite USB ASIO"] }
  ],
  "midi": ["Digital Piano"]
}
```
To choose devices, change the `audio.*` and `midi.*` settings. When MIDI inputs are plugged in or out, every WebSocket client gets a `devices` event with the new list.

### Settings
Settings are generic: every one has a dotted name (`string.gain`, `audio.bufferSize`), and the same names are used in `settings.toml`, in this API and in the web UI. A setting added in a later version of piano-lab appears here with no change to the API.

A value is a number, a text (at most 256 characters), a list of texts (at most 64) or a curve. Names are dotted words of at most 64 characters, and one message holds at most 256 settings.

A **curve** is a setting that varies along the keyboard, such as each hammer's mass: a list of `[key, value]` points, keys as MIDI note numbers from 21 (A0) to 108 (C8), in order, each key at most once, 1 to 88 points (one on every key, so a string scale can be written key by key). For example `[[21, 11], [60, 7.5], [108, 3.5]]`. Between points the value follows a smooth curve through them that never overshoots them: a monotone cubic through the values' logarithms (Fritsch and Carlson's, as SciPy's `PchipInterpolator`), so two points make a straight line on a log scale and points on neighbouring keys make a step. Below the first point and above the last, it stays level. A curve is always changed whole.

#### `GET /api/v0/settings/schema`
Every setting's description, for drawing controls:
```json
[
  {
    "name": "string.gain",
    "kind": "number",
    "min": 0,
    "max": 1,
    "unit": "",
    "description": "Peak amplitude of one key at full velocity",
    "defaultValue": 0.25,
    "integer": false,
    "restartsDevices": false,
    "startupOnly": false
  },
  {
    "name": "server.listen",
    "kind": "text",
    "unit": "",
    "description": "Who can reach piano-lab: \"local\" is this computer only; \"network\" adds devices on the network, once paired",
    "defaultValue": "local",
    "integer": false,
    "restartsDevices": false,
    "startupOnly": false,
    "choices": ["local", "network"]
  },
  {
    "name": "midi.inputs",
    "kind": "textList",
    "unit": "",
    "description": "MIDI inputs to open, as the system names them; empty for all of them",
    "defaultValue": [],
    "integer": false,
    "restartsDevices": true,
    "startupOnly": false
  },
  {
    "name": "hammer.mass",
    "kind": "curve",
    "min": 0.5,
    "max": 50,
    "unit": "g",
    "description": "Mass of each hammer: heavier stays on the string longer, darker",
    "defaultValue": [[36, 4.9], [60, 2.97], [96, 2.2]],
    "integer": false,
    "restartsDevices": false,
    "startupOnly": false,
    "replaces": ["hammer.massLow", "hammer.massHigh"]
  }
]
```
- `kind` is `number`, `text`, `textList` (a list of texts) or `curve`.
- `min` and `max` are given for numbers and curves (a curve's values); `integer` says whole numbers only (for a curve, each point's value, such as `string.strings`).
- `replaces`, for some curves only: the two settings, a value at A0 and one at C8, that the curve took the place of. A `settings.toml` written before curves may still hold them; it's read into the curve, as a straight line on a log scale between them, and written back as the curve.
- `restartsDevices`: changing it reopens the audio or MIDI devices, with a short dropout.
- `startupOnly`: it is read when piano-lab starts and can only be changed in `settings.toml`, while piano-lab is stopped (`server.port`). Changing it here is refused.
- `choices`, for some texts only: the values it may take.

#### `GET /api/v0/settings/presets`
The presets: settings chosen together, to be set at once. Today they're the pianos, each a whole piano's design from published sources: every one of its strings' design settings (`string.length`, `string.coreDiameter`, `string.woundStrings`, `string.windingDiameter`, `string.youngsModulus`, `string.strings`) and every `soundboard.*` setting:
```json
[
  {
    "name": "concertGrand",
    "title": "Concert grand (Steinway D)",
    "about": "Chabassier and Duruflé, Physical parameters for piano modeling, INRIA RT-0425, 2012, appendix A: ...",
    "values": {
      "string.length": [[21, 2009], [22, 2013], ...],
      "string.woundStrings": 20,
      ...
    }
  },
  ...
]
```
To choose one, send its `values` as a change (`POST /api/v0/settings` or a `settings.set` command). The first is piano-lab's built-in piano. Settings that match none of them make a design of your own.

#### `GET /api/v0/settings`
Every setting's current value, by name: `{"audio.bufferSize": 0, "string.gain": 0.25, "midi.inputs": [], ...}`.

#### `POST /api/v0/settings`
Changes some settings: the body names only the ones to change.
```powershell
curl.exe -X POST http://localhost:4440/api/v0/settings -H "Content-Type: application/json" -d '{\"string.gain\": 0.4}'
```
- **All or nothing:** if any name is unknown, any value out of range or not one of its `choices`, any curve not valid, or any setting `startupOnly`, nothing changes, and the reply is a 422 `refused` with the piano's own message.
- On success, the reply is every setting's value after the change, and every WebSocket client gets a `settings` event.
- Changes apply live: a ringing note keeps sounding, a tuning change bends it, and a gain change is heard from the next note. Device settings reopen the devices.
- They're saved to `settings.toml` about a second after the last change, by the web server (the audio service never touches the file). If it can't be written, that's logged once and tried again every few seconds until it works. Each save writes `settings.toml.new` first, so a crash or power cut in the middle of one loses nothing: the next start finishes it. If the file was edited by hand since piano-lab last read or wrote it, it's first copied to `settings.toml.bak`.

### Recording
- **`POST /api/v0/recording/start`** starts recording the output to a new WAV file in the `recordings` folder: `{"file": ".../piano-lab 2026-11-27 15-04-32.wav"}`.
- **`POST /api/v0/recording/stop`** stops it and finishes the file: `{"file": "...", "seconds": 12.5}`.

### Pairing
How a device on the network gets in, and how this computer manages who has. Network mode must be on.

- **`POST /api/v0/pairing/code`** (this computer only) shows a new code, replacing any before it, and lifts a lock: `{"code": "12345678", "expiresAt": 1795000000000, "urls": ["http://192.168.1.23:4440"]}`. The code works once, for 5 minutes. `urls` are where devices reach piano-lab, one for each network this computer is on, likeliest first: the one its own traffic to the wider network goes out on (usually the Wi-Fi or Ethernet), and virtual adapters' (WSL, Hyper-V, VirtualBox, Docker) last. While network mode is off, it's a 422 `refused`; while it's on but this computer is on no network, `urls` is empty.
- **`POST /api/v0/pairing/pair`** pairs a device: `{"code": "12345678", "name": "Chrome on Android"}`. The name is up to 64 characters, with no control characters, and is shown in this computer's list. The reply holds the device's token and its entry in the list: `{"token": "...", "device": {"id": "...", "name": "Chrome on Android", "pairedAt": ..., "lastSeen": ...}}`. A browser also gets the token as an `HttpOnly`, `SameSite=Strict` cookie, `piano-lab-token`. A wrong, expired or used code is a 403 `wrong-code`; after 10 of them, every code is a 403 `pairing-locked` until this computer shows a new one.
- **The token** goes with every request after that: the cookie, or `Authorization: Bearer <token>` from scripts. It lasts until the device is unpaired. piano-lab keeps only a hash of it, in `paired-devices.json` in the install folder.
- **`GET /api/v0/client`** says who's asking: `{"thisComputer": true}`, or `{"thisComputer": false, "device": {...}}` for a paired device. A browser's cookie is renewed when it asks, so it lasts while it's used (browsers keep a cookie for at most 400 days).
- **`GET /api/v0/pairing/devices`** (this computer only) lists the paired devices in the order they paired, each with `id`, `name`, `pairedAt` and `lastSeen` (milliseconds since 1970, UTC; `lastSeen` to the minute).
- **`POST /api/v0/pairing/unpair`** (this computer only) forgets a device, `{"id": "..."}`: its token stops working, and its open connections, the WebSocket included, are closed at once. An unknown id is a 404.

From a script on another machine, once a code is showing on this computer:
```powershell
curl.exe -X POST http://192.168.1.23:4440/api/v0/pairing/pair -H "Content-Type: application/json" -d '{\"code\": \"12345678\", \"name\": \"My script\"}'
```
```powershell
curl.exe http://192.168.1.23:4440/api/v0/status -H "Authorization: Bearer <token>"
```

## Live traffic (WebSocket)
Connect to `ws://localhost:4440/api/v0/live`. There are no requests and replies: clients send commands, and piano-lab sends events to every client, so a change made anywhere shows up everywhere. Every message is one JSON object, as text, with a `type`.

### Commands (client to piano-lab)
| `type` | Fields | |
|---|---|---|
| `note.on` | `key` (MIDI note number, 0–127; the piano's keys are 21–108), `velocity` (0–1) | A key pressed, e.g. on screen |
| `note.off` | `key` | A key released |
| `pedal` | `down` (true or false) | The sustain pedal put down or lifted, e.g. on screen. It's down while any source holds it down: a MIDI pedal, or the clients (which share one pedal between them) |
| `settings.set` | `values` (settings by name, as for `POST /api/v0/settings`; `server.*` from this computer only) | Change settings live |

```json
{ "type": "note.on", "key": 60, "velocity": 0.8 }
```
On one connection, commands are carried out in the order they're sent. If the audio service falls far behind (about 1 MiB of commands waiting), new ones are dropped, each answered with an `error` event, until it catches up.

### Events (piano-lab to clients)
| `type` | Fields | When |
|---|---|---|
| `service` | `state` (as in the status) | On connecting, and whenever it changes |
| `settings` | `values` (every setting) | On connecting, and after any change, from any client |
| `devices` | `devices` (as `GET /api/v0/devices` answers) | When MIDI inputs are plugged in or out. Not sent on connecting: read `GET /api/v0/devices` then |
| `keys` | `keys` (MIDI note numbers held down, lowest first) | On connecting, and whenever they change, from any source: a MIDI keyboard or a client |
| `played` | `notes` (each `{key, velocity}`: the MIDI note number, and the MIDI velocity over 127, 0–1; oldest first) | Whenever notes are played, from any source, a few dozen times a second at most; for showing which velocities a keyboard sends |
| `pedal` | `down` (true or false): whether the sustain pedal is down | On connecting, and whenever it changes, from any source: a MIDI pedal or a client |
| `level` | `peak` (the loudest sample since the last one, 0 to 1; more when clipping) | About 30 times a second while anything sounds, then one `0` |
| `load` | `peak` and `average`: how much of the audio blocks' time the piano took to render over the last second, for the busiest block and over them all (1 is all of it; more means late blocks, heard as glitches) | Once a second while an audio output is open |
| `problems` | `problems`: the lasting problems true now, each with `level` (`warning` or `error`) and `message`, the most serious first; empty when all's well | On connecting, and whenever one begins or ends. A lasting problem is one that stays true until something changes, e.g. no MIDI input plugged in, or an audio output that wouldn't open |
| `log` | `level` (`info`, `warning` or `error`), `message`, `at` (when it was logged, in milliseconds since 1970, UTC), `problem` (true when the line says a lasting problem began; `problems` says when it ends) | A line from piano-lab's log, e.g. a device that couldn't be opened. On connecting, the last 100 lines come first, so a client hears about problems from before it connected. Warnings and errors with `problem` false are one-offs, e.g. notes dropped because the audio side fell behind |
| `soundboard` | `soundboard`: the board laid out from the settings, in metres, in its own plane (x across the keyboard from the spine, the bass side; y along the strings, away from where they start; the board's front edge is y = 0): `outline` (a closed polygon of `{x, y}` points), `outlineCrosses` (true when it crosses itself), `ribs` (each `{from, to}`, its centre line), `ribWidth`, and `keys` (every key, A0 first, each `{start, bridge, bassBridge, onBoard}`: where its strings start and meet their bridge, whether that's the bass bridge, and whether the bridge point is on the board) | On connecting, and after any change to the board's settings or the strings' lengths |
| `soundboardModes` | `modes`: the board's modes, solved from it (step 6.3): `state` (`solving`, then `solved`, or `unsolvable` for an outline that crosses itself or leaves no board inside), `cutoff` (Hz, the rib cutoff, where the ribs start to trap waves between them), `upTo` (Hz, what they're solved up to: the cutoff, or 2 kHz if that's lower), `count` (how many below it), `lowest` (the lowest few, Hz) and `seconds` (how long solving took) | On connecting (the latest), and with every `soundboard` event (`solving`), then once solved |
| `error` | `message` | To one client only: a command it sent was invalid, or refused by the piano |

A client that falls behind skips `level` events until it catches up; every other event is always sent.

## Trying it
With piano-lab running, from PowerShell:
```powershell
curl.exe http://localhost:4440/api/v0/status
```
```powershell
npx piano-lab status
```
For the WebSocket, any client works: for example, `npx wscat -c ws://localhost:4440/api/v0/live`, then type `{"type":"note.on","key":69,"velocity":0.8}`.
