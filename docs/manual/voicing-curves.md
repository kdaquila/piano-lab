# Voicing along the keyboard: curves

Some settings are different for every key: how heavy each hammer is, how stiff its felt is, where it strikes the string, and how long a held note rings. Each of these is a **curve** over the keyboard, set with a few points.

## Where they are
Open **Settings** (the gear) and look under **Voicing along the keyboard**. Each curve shows a small drawing and a summary, for example *11 g at A0 to 3.5 g at C8, 2 points*. Tap it to open its editor.

## The editor
The curve is drawn over a keyboard, A0 at the left and C8 at the right. Values go up the side on a log scale, so each step up is the same ratio (double, say), as the ear hears it.

- **Move a point:** drag it. It moves a whole key at a time, and stays between its neighbours.
- **Add a point:** tap the plot where you want it.
- **Remove a point:** hold it still for a moment with a finger or pen, or choose it and press **Remove point** (or Delete). A curve always keeps at least one point.
- **Type a point exactly:** the chosen point's key (as a MIDI note number, 60 is middle C) and value have their own fields. Press Enter, or leave the field, to set them.
- **With a keyboard:** Tab to a point; the arrows move it a key left or right, or its value a little up or down (more with Shift); Delete removes it.
- **Reset to built-in** puts the curve back as piano-lab comes.

Changes are heard from the next note you play, as the hammers and strings take them on.

## How the curve runs between points
Between points the curve is smooth, and it never goes past the points on either side: no bumps you didn't put there. Two points make an even slope from one to the other; two points on neighbouring keys make a step, like the jump where a piano's bass strings become wound. Before the first point and after the last, the value stays level.

## In settings.toml
A curve is written as its points, each `[key, value]`:
```toml
[hammer]
mass = [[21, 11], [60, 7.5], [108, 3.5]]
```
Settings files from before curves had a value at A0 and one at C8, such as `massLow` and `massHigh`. piano-lab reads them as a two-point curve, says so in the log, and writes the curve the next time it saves.
