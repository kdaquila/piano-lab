// The WebSocket side of the web API (`/api/v0/live`): live traffic, with no request and reply.
// Clients send commands; piano-lab sends events to every client, so a change made in one place
// shows up everywhere. Every message is one JSON object with a `type`. See docs/web-api.md.

import { Type } from 'typebox';
import { Devices, Key, LogLevel, Problem } from './audio.ts';
import { ServiceState } from './http.ts';
import { SettingValues } from './settings.ts';
import { Soundboard, SoundboardModes } from './soundboard.ts';

// --- Commands: client to piano-lab ---------------------------------------------------------------

/** A key pressed (e.g. on screen). */
export const NoteOnCommand = Type.Object(
    {
        type: Type.Literal('note.on'),
        key: Key,
        /** How hard, 0 to 1. */
        velocity: Type.Number({ minimum: 0, maximum: 1 }),
    },
    { additionalProperties: false },
);

/** A key released. */
export const NoteOffCommand = Type.Object(
    { type: Type.Literal('note.off'), key: Key },
    { additionalProperties: false },
);

/** The sustain pedal put down or lifted (e.g. on screen). */
export const PedalCommand = Type.Object(
    { type: Type.Literal('pedal'), down: Type.Boolean() },
    { additionalProperties: false },
);

/**
 * Change some settings, live. All or nothing: if piano-lab refuses any of them, nothing changes
 * and only this client gets an `error` event. Otherwise every client gets a `settings` event.
 */
export const SetSettingsCommand = Type.Object(
    { type: Type.Literal('settings.set'), values: SettingValues },
    { additionalProperties: false },
);

/** Any command a client may send. */
export const Command = Type.Union([
    NoteOnCommand,
    NoteOffCommand,
    PedalCommand,
    SetSettingsCommand,
]);
export type Command = Type.Static<typeof Command>;

// --- Events: piano-lab to clients ----------------------------------------------------------------

/** The keys held down changed (from any source), or a client just connected. */
export const KeysEvent = Type.Object({
    type: Type.Literal('keys'),
    /** MIDI note numbers, lowest first. */
    keys: Type.Array(Type.Integer()),
});

/** A note played, with its velocity. */
export const PlayedNote = Type.Object({
    /** MIDI note number. */
    key: Type.Integer(),
    /** 0 to 1: the MIDI velocity over 127. */
    velocity: Type.Number(),
});
export type PlayedNote = Type.Static<typeof PlayedNote>;

/**
 * Notes were played (from any source: a MIDI keyboard or a client), oldest first, for showing
 * which velocities a keyboard sends. Sent a few dozen times a second at most, while notes are
 * played.
 */
export const PlayedEvent = Type.Object({
    type: Type.Literal('played'),
    notes: Type.Array(PlayedNote),
});

/**
 * The sustain pedal went down or came up (from any source: a MIDI pedal or a client), or a client
 * just connected. It's down while any of them holds it down.
 */
export const PedalEvent = Type.Object({
    type: Type.Literal('pedal'),
    down: Type.Boolean(),
});

/** The output level, about 30 times a second while anything sounds, then one 0. */
export const LevelEvent = Type.Object({
    type: Type.Literal('level'),
    /** The loudest sample since the last one, 0 to 1 (more when clipping). */
    peak: Type.Number(),
});

/** How much of the audio blocks' time the piano took to render, once a second while audio runs. */
export const LoadEvent = Type.Object({
    type: Type.Literal('load'),
    /** The busiest block's share of its time over the last second: 1 is all of it. */
    peak: Type.Number(),
    /** The share over all the blocks in the last second. */
    average: Type.Number(),
});

/**
 * A line from piano-lab's log (from `info` up). A client that connects is sent the recent lines
 * first, so it hears about problems from before it connected (e.g. a device that didn't open).
 */
export const LogEvent = Type.Object({
    type: Type.Literal('log'),
    level: LogLevel,
    message: Type.String(),
    /** When it was logged, in milliseconds since 1970 (UTC). */
    at: Type.Number(),
    /**
     * The line says a lasting problem began, which `problems` events list for as long as it
     * lasts. Other warnings and errors are one-off: something happened, and that's all.
     */
    problem: Type.Boolean(),
});

/**
 * The lasting problems changed (one began or ended), or a client just connected: every one true
 * now, the most serious first; empty when all's well.
 */
export const ProblemsEvent = Type.Object({
    type: Type.Literal('problems'),
    problems: Type.Array(Problem),
});

/** Every setting's value: after any change, from any client, or when a client connects. */
export const SettingsEvent = Type.Object({
    type: Type.Literal('settings'),
    values: SettingValues,
});

/**
 * The MIDI inputs plugged in changed: every device there is now, as `GET /api/v0/devices`
 * answers. Not sent on connecting: read the devices then.
 */
export const DevicesEvent = Type.Object({
    type: Type.Literal('devices'),
    devices: Devices,
});

/** What the audio service is doing changed, or a client just connected. */
export const ServiceEvent = Type.Object({
    type: Type.Literal('service'),
    state: ServiceState,
});

/**
 * The soundboard laid out from the settings (its own, and the strings' lengths): after a change to
 * any of those, or when a client connects.
 */
export const SoundboardEvent = Type.Object({
    type: Type.Literal('soundboard'),
    soundboard: Soundboard,
});

/** The soundboard's modes: being solved, then solved; and when a client connects. */
export const SoundboardModesEvent = Type.Object({
    type: Type.Literal('soundboardModes'),
    modes: SoundboardModes,
});

/** Sent to one client only: a command it sent was invalid or refused. */
export const ErrorEvent = Type.Object({
    type: Type.Literal('error'),
    /** What went wrong, for people. */
    message: Type.String(),
});

/** Any event piano-lab sends. */
export const Event = Type.Union([
    KeysEvent,
    PlayedEvent,
    PedalEvent,
    LevelEvent,
    LoadEvent,
    LogEvent,
    SettingsEvent,
    DevicesEvent,
    ProblemsEvent,
    ServiceEvent,
    SoundboardEvent,
    SoundboardModesEvent,
    ErrorEvent,
]);
export type Event = Type.Static<typeof Event>;
