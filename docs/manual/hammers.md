# The hammers: how a key strikes its string

Each key throws a felt-covered hammer at its string. piano-lab works out the strike as it happens: the hammer squashes its felt against the string, the felt pushes back, the string moves away, and a moment later the hammer bounces off. How hard you play sets how fast the hammer flies, through the [touch](touch.md): with the built-in touch, from 0.25 m/s at the softest to 6 m/s at the loudest, as measured on real grands.

## Why loud notes sound brighter
Piano felt is soft when lightly squashed and gets much harder the more it's squashed. A fast hammer squashes it further, so it pushes harder and leaves the string sooner, and a short, sharp push sets the high overtones ringing. A slow hammer stays on the string longer and mostly sounds the low ones. So playing louder doesn't only make a note louder: it makes it brighter, as on a real piano.

How long a hammer stays on its string at full speed: about 3 ms in the bass, under 1 ms at the top.

## The settings
Under **Settings → Voicing along the keyboard**, each of these is a [curve](voicing-curves.md) along the keyboard:

- **Strike position:** where the hammer hits, as a fraction of the string's length from its end (about 1/9 in the bass, 1/16 at the top). An overtone with a still point there can't be sounded at all.
- **Hammer mass**, in grams: a heavier hammer stays on the string longer, and the note is darker.
- **Felt stiffness:** how hard the felt is (K, in newtons per metre to the power p). Harder felt is brighter.
- **Felt hardening (exponent):** how much harder the felt gets as it's squashed (p). A higher value brightens loud notes more than soft ones.

piano-lab's own hammers are the three Chaigne and Askenfelt measured and used in their piano model (JASA 95, 1994): C2's, C4's and C7's, with the keys between them in between, and the keys beyond them as the nearest. They're heavier and softer in the bass, lighter and much harder in the treble.

Like the strings' settings, any values within the ranges are allowed, even ones no piano has, so odd hammers can be tried by ear.

## In settings.toml
```toml
[hammer]
strikePosition = [[21, 0.125], [108, 0.0625]]
mass = [[36, 4.9], [60, 2.97], [96, 2.2]]
feltStiffness = [[36, 4e8], [60, 4.5e9], [96, 1e12]]
feltExponent = [[36, 2.3], [60, 2.5], [96, 3]]
```
Files from before the hammers were worked out this way may have `stiffness` (or `stiffnessLow` and `stiffnessHigh`) under `[hammer]`, and `attackT60` under `[string]`. piano-lab says in the log that they're no longer used, and leaves them out the next time it saves.
