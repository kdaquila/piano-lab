# The strings: choosing a piano's, or designing your own

Each key's string is described the way a piano maker designs it: how long it is, how thick its steel wire is, and, in the bass, the copper wound round it. piano-lab works out the rest as a piano tuner would find it.

## Choosing a piano's strings
**Strings**, on the main screen and in **Settings**, picks a whole piano's strings at once:

- **Concert grand (Steinway D)**, piano-lab's own. From Chabassier and Duruflé's measurements of a Steinway D (INRIA report RT-0425, 2012). Their scale runs from C1 to B7; the bottom three keys and C8 continue its trend.
- **Smaller grand (Steinway B)**, from Steinway's own scale for its 211 cm model B, as Bogucki, Włodarczyk and Nurowski give it (Archives of Acoustics, 2025).
- **Upright (Nyström)**, measured on a Nyström upright by the same authors. Its top three keys continue its trend.

Switching is heard from the next note: the bass changes most, as that's where the pianos differ most. Once you change any of the string settings yourself, the choice shows **Your own design**.

## What each string is made of
Under **Settings → Strings**, each of these is a [curve](voicing-curves.md) along the keyboard:

- **Speaking length:** the part of the string that sounds, in millimetres: about 2 m in a concert grand's bass, 5 cm at the top.
- **Core wire:** the steel wire's diameter, in millimetres (the whole wire on a plain string).
- **Wound strings:** how many keys from A0 up have copper wound round their core. Above them, the strings are plain steel.
- **Copper winding:** the diameter of the copper wire wound on the wound strings. It makes the string heavier without making it stiffer, so a bass string can sound low without being impossibly long.
- **Wire stiffness:** the steel's Young's modulus, in gigapascals (piano wire is about 202).

## What they decide
- **Tension:** a tuner tightens each string until it sounds its note, so its tension follows from its length, its weight and its pitch: T = 4 μ (L f)², where μ is its weight per metre. The concert grand's strings pull with 560 to 1800 newtons each, about 20 tonnes in all.
- **Stiffness:** a steel wire bends like a spring, so a string's overtones sit a little sharp of whole multiples of its pitch. How much (its inharmonicity) comes from the core: B = π³ E d⁴ / (64 T L²). Short, thick strings are the stiffest, which is why the top notes sound bright and glassy, and why the strings jump in stiffness at the bass break, where the bass bridge ends and the strings get longer.
- **Tuning:** piano-lab stretch-tunes the piano to its strings' stiffness, as a tuner does, so a stiffer design stretches the octaves further.
- **How long a note rings:** each overtone dies away by what it loses, and nothing else sets it:
  - **To the bridge.** The string ends on a bridge that gives a little under it, and each swing moves the bridge and gives it some energy. A tight, heavy string pushes hardest, so it loses fastest: the loss is T / (L Z), where Z is how hard the bridge is to move (about 1000 kg/s, as measured on real pianos). That's why the short, tight treble strings die in under a second while the bass rings for about ten.
  - **Inside the wire and to the air.** The steel rubs inside itself as it bends, more the higher the overtone, so the high overtones die first and a held note mellows. The air drags on the wire a little, which matters most low down.

  So the decay follows the design: a longer or heavier string at the same pitch dies sooner, and stiffer steel loses its high overtones faster. A held note decays in one straight line for now; the two or three strings of a real note, coupled through the bridge, will make it fall fast and then ring on quietly (milestone 5).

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
```
Files from before piano-lab described the strings may have `bassInharmonicityA0` and `bassInharmonicityFall`, and files from before the strings' losses decided their decay may have `decayT60` (or `decayT60Low` and `decayT60High`) and `partialLossT60`. piano-lab says in the log that they're no longer used, and leaves them out the next time it saves.
