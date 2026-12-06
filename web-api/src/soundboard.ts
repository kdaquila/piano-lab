// The soundboard as the audio service lays it out from its settings (step 6.2): its outline, its
// ribs, and where each key's strings lie, for drawing it.

import { Type } from 'typebox';

/**
 * A point on the soundboard's plane, in metres: x across the keyboard from the spine (the bass
 * side), y along the strings, away from where they start. The board's front edge is y = 0.
 */
export const BoardPoint = Type.Object({ x: Type.Number(), y: Type.Number() });
export type BoardPoint = Type.Static<typeof BoardPoint>;

/** One of the soundboard's ribs, along its centre line. */
export const BoardRib = Type.Object({ from: BoardPoint, to: BoardPoint });
export type BoardRib = Type.Static<typeof BoardRib>;

/** Where one key's strings lie on the soundboard. */
export const BoardKey = Type.Object({
    /** Their front end, where they start to speak. */
    start: BoardPoint,
    /** Where they meet their bridge. */
    bridge: BoardPoint,
    /** On the bass bridge, not the treble one. */
    bassBridge: Type.Boolean(),
    /** The bridge point is inside the board's outline. */
    onBoard: Type.Boolean(),
});
export type BoardKey = Type.Static<typeof BoardKey>;

/** The soundboard laid out. */
export const Soundboard = Type.Object({
    /** A closed polygon: the last point joins the first. */
    outline: Type.Array(BoardPoint),
    /** The outline crosses itself, which no board can. */
    outlineCrosses: Type.Boolean(),
    ribs: Type.Array(BoardRib),
    /** Each rib's width, in metres. */
    ribWidth: Type.Number({ minimum: 0 }),
    /** Every key, A0 first. */
    keys: Type.Array(BoardKey),
});
export type Soundboard = Type.Static<typeof Soundboard>;

/**
 * The soundboard's modes (step 6.3): "solving" as soon as the board changes, then "solved", or
 * "unsolvable" for a board that can't be (an outline that crosses itself, or leaves no board
 * inside).
 */
export const SoundboardModes = Type.Object({
    state: Type.Union([
        Type.Literal('solving'),
        Type.Literal('solved'),
        Type.Literal('unsolvable'),
    ]),
    /** Hz: the rib cutoff, above which the ribs trap waves between them. */
    cutoff: Type.Number({ minimum: 0 }),
    /** Hz: what the modes are solved up to: the cutoff, or 2 kHz if that's lower. */
    upTo: Type.Number({ minimum: 0 }),
    /** How many modes there are below the cutoff. */
    count: Type.Integer({ minimum: 0 }),
    /** The lowest few, in Hz. */
    lowest: Type.Array(Type.Number({ minimum: 0 })),
    /** How long solving took, in seconds. */
    seconds: Type.Number({ minimum: 0 }),
});
export type SoundboardModes = Type.Static<typeof SoundboardModes>;
