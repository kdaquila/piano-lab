# Security: piano-lab's threat model

This is the threat model every security decision in piano-lab is checked against ([vision.md](vision.md#security-first)). Each threat names its defence, or says why a gap is accepted. When a change opens a new way in, or closes one, this file changes in the same PR.

To report a vulnerability, see [SECURITY.md](../SECURITY.md).

## What we protect

1. **The user's computer.** Above all, no bug in piano-lab may let anyone run code on it, or read or write files outside piano-lab's own folder.
2. **The user's files and settings:** piano-lab's `settings.toml`, its recordings and its logs.
3. **The user's use of the piano:** someone else shouldn't be able to play it, stop it or change its settings.

What we *don't* protect: secrecy. Nothing piano-lab handles is private (it's music, device names and settings), so nothing it sends is encrypted (see [gap G4](#accepted-gaps)).

## Who from

| | Attacker | What they can do today |
|---|---|---|
| A1 | **Websites** open in the user's browser | Make the browser send requests to `localhost`; try DNS rebinding |
| A2 | **Other software on this computer**, run by the same user | Anything the user can do (already) |
| A3 | **Other Windows accounts** on this computer | Connect to `localhost` |
| A4 | **Devices on the same network** (a hacked TV, a guest's laptop) | Nothing until network mode (0.9); then connect to piano-lab's port |
| A5 | **People who know the Wi-Fi password** | As A4, and read and change unencrypted traffic on the network |
| A6 | **Shared and public networks** (café, hotel, office) | As A5, with strangers |
| A7 | **The supply chain:** a compromised dependency (npm or C++) or toolchain | Run code at build time or inside piano-lab |
| A8 | **Crafted files** opened with `piano-lab render` (MIDI, MusicXML) or put in place as `settings.toml` | Feed the parsers anything |

## Where input comes in

| Way in | Parsed by | Reachable by |
|---|---|---|
| HTTP and WebSocket on port 4440 | the web server (TypeScript, Fastify, TypeBox schemas) | A1, A2, A3; A4–A6 in network mode |
| The service pipe | the audio service (C++, glaze), only lines the web server built from validated input | the web server only |
| MIDI from devices | JUCE, then the audio service's live MIDI | whoever plugs in a device |
| MIDI and MusicXML files (`render`) | the audio service (C++; JUCE's MIDI and XML readers) | A8: whoever gives the user a file |
| `settings.toml` (and `settings.toml.new`, left by a save that was cut off) | the web server's settings layer (TypeScript, toml-eslint-parser), also for `piano-lab render`, `piano-lab losses` and `piano-lab directivity`; the audio service is given only values the layer checked | A2, A8 |
| npm packages and C++ sources | npm; CMake and CPM | A7 |

The design keeps C++ off the network: everything from a socket is parsed in TypeScript first, and the audio service reads only what the web server already validated and re-encoded.

## Threats and defences

### Websites in the user's browser (A1)

| | Threat | Defence |
|---|---|---|
| T1 | A website `POST`s to `http://localhost:4440/api/...` (CSRF) to change settings or stop piano-lab | **`Origin` check** on every request that changes something and on every WebSocket handshake: only piano-lab's own pages are allowed. Requests without an `Origin` (scripts, `curl`) come from software, not a web page (see A2). **JSON only:** forms and plain text are refused with 415, so even a browser that left out `Origin` couldn't send a "simple" cross-site request that we'd accept. |
| T2 | A website opens a WebSocket to piano-lab (cross-site WebSocket hijacking) | The same `Origin` check, before the upgrade; a refused handshake's socket is closed. |
| T3 | DNS rebinding: a website's name is made to resolve to `127.0.0.1`, so the browser treats piano-lab as that website's own origin and lets it read replies | **`Host` check** on every request: only `localhost`, `127.0.0.1` and `[::1]` are answered. A rebound name arrives in `Host` and is refused. |
| T4 | A website reads piano-lab's `GET` replies (status, devices, settings) | Without rebinding (T3), the browser's same-origin policy keeps replies from other sites' scripts. Every reply also says `Cross-Origin-Resource-Policy: same-origin` and `X-Content-Type-Options: nosniff`, so it can't be pulled in as a script, a style or an image either. Browsers' newer *Local Network Access* prompts add a further check, but piano-lab doesn't rely on them. |
| T5 | A website frames the web UI and tricks the user into clicking it (clickjacking) | `Content-Security-Policy: frame-ancestors 'none'`. |
| T6 | Script injection into the web UI (XSS), e.g. through a device name or a log line | React escapes all text; the web UI never sets HTML. The **Content-Security-Policy** allows only piano-lab's own scripts (`script-src 'self'`, no `unsafe-eval`, no inline scripts), so injected markup couldn't run code anyway. Inline *styles* are allowed, because MUI writes them; that's accepted (G6). |

### Other software and other accounts on this computer (A2, A3)

| | Threat | Defence |
|---|---|---|
| T7 | Software run by the user drives piano-lab | **Not a threat:** it can already do anything the user can, including edit `settings.toml` or replace piano-lab. Clients on this computer are trusted without pairing, so scripts and tools just work. |
| T8 | Another Windows account on the same computer plays notes, changes settings or stops piano-lab | **Accepted gap (G1).** |
| T9 | Software squats port 4440 before piano-lab starts and pretends to be it | **Accepted gap (G2).** piano-lab says so if its port is taken, and doesn't start. |

### The network (A4–A6), from step 0.9

Nothing on the network can reach piano-lab today: it listens on `localhost` only. Network mode is opt-in, and is designed against these threats (see [Network mode](#network-mode-and-pairing-step-09) below).

| | Threat | Defence |
|---|---|---|
| T10 | A device on the network drives piano-lab | **Pairing:** before pairing, only the web UI's static files and the pairing endpoint answer. |
| T11 | Guessing the pairing code | Codes are short-lived and single-use, and **repeated wrong guesses lock pairing** until piano-lab restarts or a new code is shown. |
| T12 | Guessing or stealing a client's token | Tokens are long and random (256 bits from the OS's secure random source); stored only as hashes; compared in constant time; unpaired from the web UI. A token can be read from unencrypted traffic by someone on the same network: **accepted gap (G4)**. |
| T13 | DNS rebinding against network mode | In network mode, `Host` must be one of this computer's own addresses (or `localhost`), never a name, and the token cookie is `SameSite=Strict` and bound to the address it was set on, so a rebound site has no token. |
| T14 | Flooding piano-lab with connections or messages | Not defended against: devices on the user's network are assumed not to abuse piano-lab, deliberately or by accident (**accepted gap G5**). Size limits on every message (1 MiB) and a queue limit towards the audio service (1 MiB, then notes are dropped and the client told) are there so piano-lab's own parts can't run out of memory on each other's bugs, and pairing attempts are limited against guessing (T11). |
| T15 | piano-lab exposed on a public network | **Windows Firewall** asks the first time network mode listens; the manual says to allow **private networks only**, which keeps piano-lab off café and hotel Wi-Fi. |

### Memory-safety bugs in C++ (A8, and anything reaching the service pipe)

| | Threat | Defence |
|---|---|---|
| T16 | A crafted service pipe line exploits the audio service | Only the web server writes to the pipe, and only from validated input. The reader still treats every line as hostile: lines over 1 MiB are refused (far above the largest valid message, about 100 KB; the audio service reports its limit in `ready`, and the web server refuses a longer request itself, with a clear error, instead of sending it), JSON is read by glaze with errors as values. **Fuzz tested** (`npm run fuzz`). |
| T17 | A crafted MIDI or MusicXML file exploits `piano-lab render` | **Fuzz tested**, with AddressSanitizer. Files come only from the user's own command line, never from the network ("no file paths or uploads from the network"). |
| T18 | A crafted `settings.toml` exploits piano-lab | Read only by the web server's settings layer, in TypeScript, never by C++. The audio service gets only values the layer checked against its schema, over the service pipe (T16). **Fuzz tested**, including writing settings back and reading them again, since device names (texts the web API passes through) end up in the file. |
| T19 | A bug that slips through anyway is exploited | The compiler's **exploit mitigations**, checked on every build: Control Flow Guard and CET shadow-stack compatibility, with ASLR and DEP (on by default). piano-lab **never runs as admin**, and **writes only inside its install folder**. |

### The supply chain (A7)

| | Threat | Defence |
|---|---|---|
| T20 | A compromised npm package runs code at install | **npm never runs install scripts** (`ignore-scripts=true` in `.npmrc`); dependencies are exact versions with a lockfile; `engine-strict` refuses old Node versions. Few dependencies, from established projects ([vision.md](vision.md#dependency-rules)). |
| T21 | A compromised C++ download | Every C++ dependency is pinned to a release and **checked by SHA-256** before use (`cmake/Dependencies.cmake`); CPM itself is vendored. |
| T22 | A known vulnerability in a dependency goes unnoticed | **npm:** GitHub's Dependabot alerts and security updates are on, and `npm run audit` checks on demand. **C++:** GitHub can't read CMake dependencies, so `npm run audit` also checks the pinned C++ releases against the [OSV](https://osv.dev) database. See [Dependencies and fixes](#dependencies-and-fixes). |
| T23 | A vulnerability in Node itself | piano-lab requires a current Node (`engines` in `package.json`); keeping Node updated is the user's, and the README says so. |

## Accepted gaps

| | Gap | Why it's accepted |
|---|---|---|
| G1 | **Other Windows accounts** on the same computer can use piano-lab while it runs (T8). | They can't get into the user's files through it: the API has no paths, and the audio service writes only inside its folder. Pairing on `localhost` would make every script and the user's own browser pair, for a computer few people share. Revisit if piano-lab is ever run as a shared service. |
| G2 | **Port squatting** (T9): software that takes port 4440 first can pose as piano-lab. | Software that runs on this computer is already trusted (T7); a page served by an impostor still has only `localhost`'s powers in the browser. |
| G3 | **Clients without an `Origin`** are allowed on `localhost`. | Only software sends requests without one; browsers always send it on cross-site writes and WebSockets. Software on this computer is trusted (T7). |
| G4 | **No encryption** in network mode. A token or the music can be read, and requests changed, by anyone on the same network who can see its traffic (on WPA2-Personal, anyone with the Wi-Fi password). | Nothing piano-lab sends is private, and a stolen token can only drive the piano, not the computer. The manual says this plainly and suggests a private network (e.g. the laptop's Mobile Hotspot). A self-signed certificate is the option for later ([milestone-0.md](plan/milestone-0.md#09-network-mode-and-pairing)). |
| G5 | **Denial of service**, deliberate or accidental, from devices on the network (e.g. flooding notes, or huge requests). | piano-lab is for a local network the user controls, and assumes the devices on it don't abuse it. It can stop or disturb the music, not get into the computer. Limits exist only so piano-lab's own parts can't run out of memory on each other's bugs, and are set far above anything valid, so they needn't grow as piano-lab does. (Websites can't reach it at all: T1, T2.) |
| G6 | **Inline styles** are allowed by the Content-Security-Policy. | MUI (Emotion) writes them. Styles can't run code, and the web UI never inserts outside HTML. |
| G7 | **MIDI devices** are trusted. | Plugging in a device is physical access to the computer. Its messages still go through JUCE's and piano-lab's MIDI handling, which ignores what it doesn't use. |

## What the 0.8 review changed

Steps 0.6 and 0.7 were reviewed against this file: the browser protections, input limits, file paths, privileges, the dependencies and the trust given to local clients. They held up; these are the changes:

- **Every reply** carries `X-Content-Type-Options: nosniff` and `Cross-Origin-Resource-Policy: same-origin`, not just the web UI's files (T4).
- **Fuzz tests** for the C++ parsers, the web server's schemas and the settings file (T16–T18). They found:
  - **A zip bomb in `.mxl` files** (T17): a compressed MusicXML file could claim any unpacked size, and JUCE reserved all of it up front, so a 700-byte file asked for 2.8 GB. Scores are now unpacked in pieces, never trusting the sizes the zip states, up to 256 MB.
  - **A settings file that couldn't be read back** (T18): numbers are saved in their shortest exact form, and for a whole number past 2⁶³ (e.g. a hand-edited `gain = 5.6e20`) that has no decimal point, so TOML read it back as an integer too large for it, and the next start couldn't read the file. Such numbers are now written as floats. (Found in the audio service's reader; the rule carried over when the [0.9 prelude](plan/milestone-0.md#09-prelude-the-settings-layer) moved the file to the web server, where the new fuzz test then found -0.0 reading back as 0.)
  - **Two replies outside the error shape**: an undecodable URL (e.g. `/%`) and a plain `GET` of the WebSocket path. Harmless, but every refusal now looks the same, with the same headers.
- **`npm run audit`** for npm and C++ advisories (T22).
- **`SECURITY.md`**, and GitHub's Dependabot alerts, security updates and private vulnerability reporting, turned on.

Already in place and confirmed: the `Host` and `Origin` checks and JSON-only bodies (0.6); size limits on every message, setting name and text (0.6), and on pipe lines (0.6); the Content-Security-Policy (0.7); no `shell` in any process piano-lab starts, and only fixed arguments; exploit mitigations checked on every build (0.1); SHA-256-pinned C++ downloads; no npm install scripts.

## Network mode and pairing (step 0.9)

The [0.9 plan](plan/milestone-0.md#09-network-mode-and-pairing), checked against the threats above. These are the rules 0.9 is built to:

- **Off by default** (`[server] listen = "local"`). Switched live from the settings panel on this computer: `"network"` adds a listener on all addresses, and turning it off closes that listener and every connection that came through it. With it off, nothing is reachable from another machine (acceptance check).
- **What answers before pairing:** the web UI's static files and the pairing endpoint, nothing else (T10). The API's `GET`s too are paired-only: device names and settings aren't secret, but answering them would widen what an unpaired attacker can probe.
- **Clients on this computer** are recognised by the connection's address (`127.0.0.1` or `::1`), never by a header, and don't pair (T7). Everything else pairs.
- **What decides who gets in is for this computer only:** switching network mode, asking for a pairing code, and listing and unpairing devices. A paired device can do everything else, so a token stolen from unencrypted traffic (G4) can drive the piano but can't pair more devices, unpair the user's own or turn network mode off.
- **Codes** (T11): 8 digits from the OS's secure random source, shown in the web UI on this computer when asked for (through an endpoint only clients on this computer reach), valid for 5 minutes and once. After 10 wrong guesses in total, pairing locks until a new code is asked for. Even unlocked, that's 10 tries in 100 million. The QR code beside it carries the code in the URL's fragment (`#pair=…`), which browsers never send to a server or in a `Referer`; the pairing screen clears it from the address bar once read.
- **Tokens** (T12): 32 random bytes, base64url. Sent as an `HttpOnly`, `SameSite=Strict` cookie (no `Secure`, since there's no HTTPS; see G4), or as `Authorization: Bearer` for scripts. Kept as SHA-256 hashes in a file in the install folder, with the device's name, when it paired and when it was last seen; compared in constant time. Checked on every request and on the WebSocket handshake. A token lasts until its device is unpaired, which closes the device's open connections at once.
- **`Host` in network mode** (T13): `localhost` names as today, or one of this computer's own IP addresses. Never a name, so DNS rebinding still fails.
- **`Origin` in network mode** (T1, T2): the same check, allowing piano-lab's own pages at any address `Host` allows.
- **Limits** (T14): none on connections, since devices on the network are assumed not to abuse piano-lab (G5); wrong pairing guesses count towards the lock (T11).
- **Windows Firewall** (T15): the first listen on all addresses brings up Windows' own prompt. The [manual](manual/network-mode.md#turning-it-on) says to tick private networks only.
- **The [manual](manual/network-mode.md#what-this-means-for-security)** says what's encrypted (by the Wi-Fi, not piano-lab), whom you trust, and how to harden it.

## Fuzz tests

Coverage-guided fuzzing finds inputs that crash a parser, with AddressSanitizer catching memory errors that don't crash.

- **C++** (`audio-service/fuzz/`): libFuzzer through MSVC's `/fsanitize=fuzzer`, with AddressSanitizer, and coverage in every library the inputs reach (JUCE and glaze included). MSVC still calls its libFuzzer support experimental, so the fuzz targets build only in their own `fuzz` preset, and nothing else depends on it. The targets:
  - `fuzz_pipe`: the service pipe. Input arriving in pieces is split into lines and read as requests; settings the audio service accepts (`settings.init` or `settings.set`), curves among them, must hold exactly the values given. Each line is also read as the settings `piano-lab render` passes a render.
  - `fuzz_midi`: MIDI files.
  - `fuzz_musicxml`: MusicXML files, plain and compressed (`.mxl`, a zip).
- **The web server** (`web-server/tests/fuzz.test.ts`, in `npm test`): property-based tests with [fast-check](https://fast-check.dev) send arbitrary and near-miss requests, WebSocket commands and audio-service lines, and check that piano-lab never fails with a 500, answers every refusal with the error shape, and passes the audio service only what the schemas allow. Requests from the network, with made-up tokens as cookies and `Bearer` headers, must reach nothing before pairing, and pairing must succeed with the code shown and nothing else. Settings files too: whatever a file sets must write out and read back the same, with nothing reported.
- **How long:** `npm run check` runs each C++ target for 10 seconds from its seeds alone (a smoke run that changes nothing; the growing corpus would take longer than that just to replay); `npm run fuzz` runs each for 5 minutes, or as long as asked (`npm run fuzz -- 600`, `npm run fuzz -- 600 fuzz_midi`). The seeds in `audio-service/fuzz/seeds/` start each target off; what runs find is kept in `build/fuzz/corpus/`, so the next run starts where the last one stopped. An input that crashes a target is saved in `build/fuzz/crashes/`, and becomes an ordinary unit test with the fix.

## Dependencies and fixes

**Watching for advisories:**
- **npm:** GitHub's Dependabot alerts are on, and Dependabot opens a PR for each security fix (security updates only, not every new version). The owner reviews them like any PR.
- **C++:** GitHub can't read `cmake/Dependencies.cmake`, so `npm run audit` looks up each pinned release in the [OSV](https://osv.dev) database, by its repository and tag, alongside `npm audit`. OSV knows many C++ projects through their Git history, but not all, and not the code a project bundles inside itself (e.g. JUCE's own copies of zlib and libpng), so "none known" isn't proof of none: JUCE's release notes are worth a look when upgrading it.
- **The habit:** `npm run audit` at the start of every plan step, and before every release.

**Getting fixes to users:** piano-lab is source-first, so a fix is a `git pull`, `npm install` and `npm run build`. Users hear about one through:
- GitHub security advisories on the repository, for anything that affects them
- releases, which users can watch on GitHub (*Watch → Custom → Releases*)

piano-lab doesn't check for updates itself (decided in 0.8). That's revisited when prebuilt npm packages arrive ([vision.md](vision.md#distribution)), since then there are versions to compare.

**Reporting a vulnerability:** GitHub's private vulnerability reporting is on; [SECURITY.md](../SECURITY.md) explains how.
