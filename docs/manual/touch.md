# The touch: matching piano-lab to your keyboard

Every MIDI keyboard turns how hard you play into a *velocity*, from 1 (the softest) to 127 (the loudest), but no two do it alike: one sends 127 at a firm press, another hardly passes 100. The touch is how piano-lab turns those velocities into the speed its hammers fly at, so you can set it to suit your keyboard and your fingers.

The touch belongs to your keyboard, not to the piano's sound: changing piano never changes it. One touch covers everything you play, your MIDI keyboards and the on-screen keys alike, and rendered MIDI files go through it too, so a render sounds as the file played live does.

## How it works
With the built-in touch, every step of velocity makes a note louder by about the same number of decibels: the hammer's speeds from the softest to the loudest are spaced by a constant ratio, and a note's peak rises in proportion to its hammer's speed. The softest is 0.25 m/s, pianissimo as Goebl, Bresin and Galembo measured it on a grand (JASA 2005), and the loudest 6 m/s, fortissimo as Boutillon did (JASA 1988).

The felt gets harder the faster it's squashed, so a loud note gains a little more than its speed alone gives it, more so in the treble. From the softest to the loudest, a note spans about 30 dB in the bass, 34 dB in the middle and 45 dB at the top.

## The settings
Under **Settings → Touch**:

- **The graph** shows the touch: velocity across, and roughly how loud a note is up, from the loudest down. Each note you play is marked on it for a few seconds, and the line below says which velocities you played. Play your softest and your loudest to see whether your keyboard reaches both ends.
- **Light or heavy:** 0 is even in decibels. Heavier (above 0) needs more force for a loud note, which suits a keyboard that sends high velocities easily. Lighter (below 0) needs less, for a keyboard that hardly reaches the top.
- **Softest hammer**, in m/s: the speed at velocity 1. Slower makes pianissimo softer and the range wider.
- **Loudest hammer**, in m/s: the speed at velocity 127. The loudest note always peaks at the volume you set, so a faster loudest hammer makes fortissimo brighter, not louder, and widens the range; above 0 dB the output's limiter keeps it from clipping.

## In settings.toml
```toml
[touch]
slowestHammer = 0.25
fastestHammer = 6
weight = 0
```
