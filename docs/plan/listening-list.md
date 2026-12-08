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

## 7.2 Hysteretic felt

- **Listen for:** the middle and the treble a little darker and rounder at the attack, the bass darker too (maybe too dark); soft and loud notes differing more in colour.
- **Render:** single notes A1, A2, A3, C4, A4, A5, A6 at pp, mf and ff (velocities 28, 60 and 108), each held 3 s.
- **Beside it:** the Iowa Steinway B (`iowa/Piano.mf.C4.aiff` and the like) and bitKlavier's Piano Bar (`bitklavier-pianobar/C4v8.wav`).
- **Measured instead:** the comparison (`npm run compare`): 16 gaps closed, mostly in the treble, and 23 opened, mostly the bass's upper partials now too quiet. Middle C is still about three times as bright as the Steinways at the attack.
- **Still known to be off:** the middle register's weak fundamental, the high partials dying too fast (7.3), the bass's fundamentals too strong against the board's (7.4).

## 7.3 Where the high partials lose their energy

- **Listen for:** the upper partials ringing on after the strike in the middle and the treble, a longer shimmer over the fundamental, where they used to die in a moment; the attack's colour unchanged.
- **Render:** single notes A3, C4, A4, A5 at mf (velocity 60), each held 4 s.
- **Beside it:** the Iowa Steinway B (`iowa/Piano.mf.A4.aiff`) and bitKlavier's Piano Bar (`bitklavier-pianobar/A4v8.wav`).
- **Measured instead:** the comparison (`npm run compare`): partials from 2 to 4 kHz lose 13 dB/s over their first second (the Steinways 18, ours 30 before), 1 to 2 kHz 16 (13; 26 before). `piano-lab losses` shows where each partial's energy goes.
- **Still known to be off:** the middle register's low partials (the 2nd to 5th) still fall too fast in the first second, the unison's first stage (7.4, 7.5); the middle's weak fundamental.

## 7.4 The board radiates from both faces

- **Listen for:** a leaner bass, its fundamentals less boomy under their upper partials but each bass note as loud against middle C as before; the stereo picture unchanged. Then try `soundboard.rimDepth` at 0 (a bare board: the bass much thinner and quieter) and 400 mm (nearer 6.5's).
- **Render:** single notes A0, A1, A2, A3, C4 at mf and ff, each held 3 s, and a low chord.
- **Beside it:** the Iowa Steinway B (`iowa/Piano.mf.A2.aiff`) and bitKlavier's binaural head (`bitklavier-binaural/A2v8.wav`).
- **Measured instead:** the comparison: A2's partials within the references' spread against its fundamental at mf (but the 3rd); A0 to A2 within the references' levels against middle C.
- **Still known to be off:** A1's fundamental still a little strong; middle C's fundamental too weak; A6 far too quiet against middle C at pp and mf (7.5).

## 7.5 Fitting the built-in piano

- **Listen for:** chords with the unisons detuned 1.2 cents (your choice, up from 0.5): do held chords' beats sweep like a synthesizer again, as at 1 cent before? Then the hammers: the middle a touch softer-edged (its felt about half as stiff), the bass struck a little nearer the end.
- **Render:** a held C major chord in the middle (C4, E4, G4) and one an octave lower, at mf, 5 s each; single notes A1, C4, A5 at pp, mf and ff.
- **Beside it:** the Iowa Steinway B (`iowa/Piano.mf.C4.aiff`) and bitKlavier's Piano Bar (`bitklavier-pianobar/C4v8.wav`).
- **Measured instead:** the comparison: 115 of 285 measurements outside the references' range (140 before), decay gaps 59 to 48, balance 54 to 39.
- **Still known to be off:** A4 too quiet against middle C (the rim's dip); A6 far too quiet; the felt's stiffness and exponent, and the strike position and mass, which the references can't tell apart (7.6).

## 7.7 Loud enough
- **Listen for:** at the built-in 0 dB, and turned up to +10 and +20 dB on your monitors: is it loud enough now? Played hard, do loud chords and the treble around D6 stay clean, without a crackle, and does anything sound squashed or pumping after a big chord (the limiter letting go over a tenth of a second)? Your own volume, set before, now plays 8 dB quieter: turn it up.
- **Measured instead:** at +20 dB, a full-velocity chord with D6 peaks at the limiter's ceiling (0.95) and no higher; below it the output is untouched.

## 6.6 Sympathetic strings

- **Listen for:** with the pedal down, a struck note blooming as the other strings answer it, and ringing on after it's let go; hold C4 down silently, strike C5 and let it go, and C4 sings on; without the pedal, the top octave and a half (no dampers) shimmering along with what's played.
- **Render:** C5 struck and let go after 0.1 s, with the pedal down and with it up, and with C4 held silently (MIDI); a loud chord with the pedal down, held 6 s.
- **Beside it:** a real piano with its pedal down, if one is to hand: the references are single notes, damped, so they don't hold sympathy.
- **Measured instead:** a free C4 answers C5 over ten times as loud as a free C#4; all 88 keys struck with the pedal down die away steadily; a key alone rings as it would with no sympathy at all.
- **Left out:** the hammer's knock setting the free strings ringing (only partials push partials); the duplex scale.

## 8.2 The lid

- **Listen for:** the treble from the bench with `soundboard.lid` on 2 (the full stick, built in), 1 (the short stick) and 0 (off): brighter and a little nearer with it up? Does the middle sound pulled to the left?
- **Render:** a C major scale over three octaves from C4, and C4, A4 and C7 struck alone, at each lid setting.
- **Beside it:** bitKlavier's binaural head at the pianist's seat (`bitklavier-binaural/`), whose lid isn't published.
- **Measured instead:** with the lid up, 120 measurements outside the references' spread against 118 without; A4 closer to middle C's level, but the bass louder against it and the middle leaning further left.
- **Left out:** a closed lid; the lid shading the direct sound.

## 8.3 Where the sound goes

- **Nothing to hear yet:** the directivity changes no render; the room (milestone 10) will be fed from it. Look instead: `npm run directivity` draws each band from above and from the player, with the lid off and on the full stick.
- **Look for:** the treble shaded straight up by the open lid and thrown out to the treble side, about level with the board; the bass about the same all round.
- **Measured instead:** with the lid up, 4 and 8 kHz are 7.6 dB weaker near straight up and about 2 dB stronger out to the treble side than back to the spine; each band's power within 0.4 dB of the lidless board's.
- **Left out:** the bass going round the lid, where the knife edge is only a rough guide (a lobe at 63 Hz); several reflections between the lid and the board.

## 9.1 Uneven unisons

- **Listen for:** the "waah": middle C and A4 held for a few seconds at mf, against the main branch's build. The upper partials shouldn't dip to nothing and swell back within the first second any more. Then `hammer.unevenness` at 20 and 40: a longer, quieter tail after the first fall?
- **Render:** middle C and A4 struck alone at mf and held 6 s, each on this branch and on main, and on this branch at each unevenness.
- **Beside it:** Iowa's Steinway B (`iowa/`) and bitKlavier's Steinway D (`bitklavier-pianobar/`) at the same notes and loudness.
- **Measured instead:** 115 measurements outside the references' spread, from 120; 45 decays outside, from 51; no compared partial rising in its first second. The middle's upper partials still fall too slowly (5 to 10 dB/s, the references 9 to 37), the next step's work.
