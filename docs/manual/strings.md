# The strings: choosing a piano's, or designing your own

Each key's string is described the way a piano maker designs it: how long it is, how thick its steel wire is, and, in the bass, the copper wound round it. piano-lab works out the rest as a piano tuner would find it.

## Choosing a piano's strings
**Piano**, on the main screen and in **Settings**, picks a whole piano at once: its strings, and the [soundboard](soundboard.md) they lie on:

- **Concert grand (Steinway D)**, piano-lab's own. From Chabassier and Duruflé's measurements of a Steinway D (INRIA report RT-0425, 2012). Their scale runs from C1 to B7; the bottom three keys and C8 continue its trend.
- **Smaller grand (Steinway B)**, from Steinway's own scale for its 211 cm model B, as Bogucki, Włodarczyk and Nurowski give it (Archives of Acoustics, 2025).
- **Upright (Nyström)**, measured on a Nyström upright by the same authors. Its top three keys continue its trend.

Each also strings its keys as that piano does: the Steinway D has 8 single-string keys and 5 two-string keys (as piano technicians relay Steinway's count), the Steinway B 8 and 12, and the Nyström 14 and 18 (both from the same paper's figure); every key above those has three strings. The unison detune is the tuner's choice, so choosing a piano leaves it alone.

Switching is heard from the next note: the bass changes most, as that's where the pianos differ most. Once you change any of the string or soundboard settings yourself, the choice shows **Your own design**.

## What each string is made of
Under **Settings → Strings**, each of these is a [curve](voicing-curves.md) along the keyboard:

- **Speaking length:** the part of the string that sounds, in millimetres: about 2 m in a concert grand's bass, 5 cm at the top.
- **Core wire:** the steel wire's diameter, in millimetres (the whole wire on a plain string).
- **Wound strings:** how many keys from A0 up have copper wound round their core. Above them, the strings are plain steel.
- **Copper winding:** the diameter of the copper wire wound on the wound strings. It makes the string heavier without making it stiffer, so a bass string can sound low without being impossibly long.
- **Wire stiffness:** the steel's Young's modulus, in gigapascals (piano wire is about 202).
- **Strings per key:** how many strings each key has, 1, 2 or 3 (a curve of whole numbers). The editor snaps each point to a whole number, and the arrow keys step by one string. Put two points on neighbouring keys for a clean step, as the presets do (the concert grand: 1 from A0, 2 from F1, 3 from A#1). Between points farther apart, each key takes the nearest whole number of the curve there, so a straight line from 3 in the bass to 1 in the treble steps down by itself. A key's strings are tuned together as a unison.
- **Unison detune:** how far apart each key's strings are tuned, in cents (a curve): on a three-string key, the outer strings sit this far below and above the middle one; on a two-string key, half this below and above the pitch.

## What they decide
- **Tension:** a tuner tightens each string until it sounds its note, so its tension follows from its length, its weight and its pitch: T = 4 μ (L f)², where μ is its weight per metre. The concert grand's strings pull with 560 to 1800 newtons each, about 20 tonnes in all.
- **Stiffness:** a steel wire bends like a spring, so a string's overtones sit a little sharp of whole multiples of its pitch. How much (its inharmonicity) comes from the core: B = π³ E d⁴ / (64 T L²). Short, thick strings are the stiffest, which is why the top notes sound bright and glassy, and why the strings jump in stiffness at the bass break, where the bass bridge ends and the strings get longer.
- **Tuning:** piano-lab stretch-tunes the piano to its strings' stiffness, as a tuner does, so a stiffer design stretches the octaves further. It tunes them as they sound on the soundboard, which pulls each overtone a little (see [the soundboard](soundboard.md)).
- **How long a note rings:** each overtone dies away by what it loses, and nothing else sets it:
  - **To the soundboard.** The string ends on a bridge on the soundboard, which gives a little under it, and each swing moves the board and gives it some energy. A tight, heavy string pushes hardest, so it loses fastest: the loss is T / L times how easily the board moves there at that overtone's frequency (its mobility). The board gives most at its own resonances, so a key whose overtone sits on one loses much more than its neighbour between two: the keys' decays are uneven, as a real piano's are. See [the soundboard](soundboard.md). A key's strings together fall faster at first: see below.
  - **Inside the wire and to the air.** The steel rubs inside itself as it bends, more the higher the overtone, so the high overtones die first and a held note mellows. The air drags on the wire a little, which matters most low down.

  So the decay follows the design: a longer or heavier string at the same pitch dies sooner, and stiffer steel loses its high overtones faster.
- **How the strings of a key sing together:** a key's two or three strings all push on the same bridge, and the bridge's motion pushes back on each of them. The hammer strikes them together, so they start in step and push hard on the bridge: the note falls fast at first. Tuned a hair apart, they drift out of step, push on the bridge less, and what's left rings on quietly: the aftersound. That is the double decay of a real piano note (Weinreich, 1977). The detune also makes the strings beat, slowly at the built-in half cent, fast when it's set to honky-tonk (5 to 10 cents). Tuned perfectly, they never drift apart, and the note dies sooner. A single-string key in the low bass decays in one straight line.
- **How a loud string stretches:** a string swinging wide is pulled a little longer, so its tension rises with its swing. That does three things, all worked out from the steel core's stiffness, area and length, with nothing to set:
  - **It glides.** The extra tension raises the pitch while the note is loud, so a fortissimo starts a cent or two sharp and settles as it fades. Played softly, it's far too small to hear.
  - **It rings along its length.** A string also stretches and shrinks along itself, like a spring, far above its pitch (near 700 Hz on a low G). The swing drives it, so it rings only when the string is struck hard: the metallic edge of a loud bass note.
  - **It adds phantom partials.** Near that ringing, pairs of the string's overtones add up to new ones at the sums of their frequencies (Conklin, 1999). They grow faster than the note, so they come in at forte and give the low bass its growl.

**String stiffness** on the main screen still scales every string's stiffness at once, from 0 (overtones exactly in tune) up, for comparing by ear.

## Designing odd strings
Any values within the settings' ranges are allowed, even ones no piano could have, so strange strings can be tried by ear. piano-lab keeps them safe: a string far too stiff for its tension is held at the stiffest it allows, and every overtone stays within what the sound card can play.

## In settings.toml
```toml
[string]
length = [[21, 2009], [22, 2013], ...]
coreDiameter = [[21, 1.323], ...]
woundStrings = 20
windingDiameter = [[21, 1.582], ...]
youngsModulus = [[21, 202]]
strings = [[21, 1], [28, 1], [29, 2], [33, 2], [34, 3]]
unisonDetune = [[21, 0.5]]
```
Files from before piano-lab described the strings may have `bassInharmonicityA0` and `bassInharmonicityFall`, and files from before the strings' losses decided their decay may have `decayT60` (or `decayT60Low` and `decayT60High`) and `partialLossT60`. piano-lab says in the log that they're no longer used, and leaves them out the next time it saves.
