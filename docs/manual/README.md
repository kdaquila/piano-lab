# The piano-lab manual

For people playing piano-lab. Building it and running it are in the [README](../../README.md); the web API, for people writing their own clients, is in [web-api.md](../web-api.md).

- [Network mode: playing from a phone or tablet](network-mode.md): turning it on, pairing a device, and what it means for your network's security
- [Voicing along the keyboard: curves](voicing-curves.md): editing the settings that differ from key to key, such as the hammers' mass
- [The touch: matching piano-lab to your keyboard](touch.md): how hard to play for soft and loud, and seeing which velocities your keyboard sends
- [The hammers: how a key strikes its string](hammers.md): why loud notes are brighter, and the hammers' mass, felt and strike position
- [The strings: choosing a piano's, or designing your own](strings.md): the string scales of real pianos, and how each string's length, wire and winding set its tension and its stiffness
- [The soundboard: how a piano's board is built, and where its strings meet it](soundboard.md): its outline, its ribs, and how the strings lie across it to its bridges

**Volume:** in decibels. At **0 dB**, the built-in level, the loudest key played alone just reaches the most your audio output can play. A piano's strikes stand far above its notes (a strike's first instant is 14 to 16 dB above the note that follows), so for a room, turn it up, to as much as **+20 dB**: piano-lab's output **limiter** then keeps the loudest strikes and chords from clipping, turning the whole output down for just as long as they need, and does nothing below that. The piano's own dynamics are untouched; only what reaches your speakers is held in. Recordings you make are of what you hear, limiter and all; `piano-lab render` writes the piano's sound unlimited, in floating point, which never clips.

**Starting over:** **Reset the piano…**, near the end of the settings, puts every setting but the audio output, the MIDI inputs and the network back as piano-lab comes, at once: the tuning, the voicing, the strings, the soundboard, the volume and the touch. It asks first, as it can't be undone. A curve's own **Reset to built-in** puts back just that curve.
