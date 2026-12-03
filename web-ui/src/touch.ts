// The touch: how a key's velocity becomes its hammer's speed, worked out as the sound engine does
// (`hammerSpeed` in sound-engine/models/src/hammer.cpp), for drawing it.

/** A touch's settings. */
export interface Touch {
    /** The hammer's speed at MIDI velocity 1, in metres per second. */
    slowestHammer: number;
    /** The hammer's speed at MIDI velocity 127, in metres per second. */
    fastestHammer: number;
    /** How heavy the touch is, -1 to 1: 0 is even in decibels. */
    weight: number;
}

/**
 * The hammer's speed for MIDI velocity `midi` (1 to 127): the speeds are spaced by a constant
 * ratio, bent by the weight. Velocities outside the range are held to it.
 */
export function hammerSpeed(touch: Touch, midi: number): number {
    const x = Math.min(Math.max((midi - 1) / 126, 0), 1);
    const bend = 4 ** touch.weight;
    return touch.slowestHammer * (touch.fastestHammer / touch.slowestHammer) ** (x ** bend);
}

/**
 * A note's peak for MIDI velocity `midi`, in decibels below the loudest the touch plays (which
 * peaks at `string.gain`). A note's peak rises in proportion to its hammer's speed (Goebl,
 * Bresin and Galembo, JASA 2005), so this is close, not exact.
 */
export function levelDb(touch: Touch, midi: number): number {
    const top = Math.max(touch.slowestHammer, touch.fastestHammer);
    return 20 * Math.log10(hammerSpeed(touch, midi) / top);
}
