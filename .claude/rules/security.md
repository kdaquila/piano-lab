---
paths:
  - "web-server/**"
  - "web-api/**"
  - "audio-service/pipe/**"
  - "audio-service/music-io/**"
  - "audio-service/settings/**"
  - "audio-service/fuzz/**"
  - "cmake/Dependencies.cmake"
  - "package.json"
  - "**/package.json"
  - "docs/security.md"
---

# Security (docs/security.md)

- `docs/security.md` is the threat model. Check a change against it: a new way in (a route, a message, a file format, a setting that's a text or a path, a dependency) gets its threat and defence there in the same PR, or an accepted gap with its reason.
- Nothing from the network reaches C++ unparsed: the web server validates it against the web-api schemas first. Never add a file path or an upload to the web API.
- A new parser in the audio service gets a fuzz target in `audio-service/fuzz/` (and its name in `scripts/audio/fuzzing.ts`). A new route or command is covered by `web-server/tests/fuzz.test.ts`'s generators.
- `settings.toml` is read only by the web server's settings layer; its round trip is fuzzed in `web-server/tests/fuzz.test.ts`. Never give the audio service a file reader for it again.
- A crash `npm run fuzz` finds becomes an ordinary unit test with the fix.
- Run `npm run audit` at the start of each plan step. Upgrading a C++ dependency changes its version and SHA-256 together.
