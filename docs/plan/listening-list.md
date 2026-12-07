# Listening list (the unattended run, 2026-12)

During the owner's unattended run (2026-12-07 on), each check that needed the owner's ears was replaced by a measurement against real recordings. This list keeps those checks for the owner, to make when the run stops: what to listen for, how to render it, and the reference to hear beside it.

The references are in the local cache (`D:\kdaquila_Dev\piano-lab-references\`, never committed). Render with the built-in settings only, so your own `settings.toml` doesn't colour it:

```powershell
npm run render -- <file> --settings <an empty file>
```

## 6.5 Hearing the board

- **Listen for:** the piano wide on headphones, the middle register a little to the left and the treble to the right; a body under each note; a short, low knock at the strike, plainest on the top keys.
- **Render:** a few single notes from C2 to C8, struck firmly (velocity about 100), and a chord or two with the pedal.
- **Beside it:** bitKlavier's binaural head at the pianist's seat (`bitklavier-binaural/C4v8.wav`), for the width and the knock.
- **Measured instead:** each note's level in the two ears (middle C 4 dB louder on the left, C8 10 dB louder on the right, C2 even); the knock 14 to 23 dB under each note's peak from C4 up, and 38 dB under it at C2.
- **Still known to be off** (milestone 7's work): the brassy "waah" the owner has heard since milestone 2, a weak fundamental under loud 2nd to 5th partials in the middle, and high partials that die too fast.
