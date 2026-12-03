// Settings in the web API: generic, by name, described by the schemas of the parts that own them
// (the web server's `[server]`, the audio service's sections; see docs/web-api.md). The web
// server's settings layer checks names, kinds and ranges against them.

import { Type } from 'typebox';

/** The longest setting name, in characters. Today's longest is about 20. */
export const maxSettingNameLength = 64;

/** The longest text in a setting value, in characters (device names are the longest texts). */
export const maxSettingTextLength = 256;

/** The most texts in a list value (e.g. MIDI inputs). */
export const maxSettingListLength = 64;

/** The most settings in one message: every setting, or the ones to change. */
export const maxSettings = 256;

/** The most points in a curve: one on every key (as the audio service's `engine_core::maxCurvePoints`). */
export const maxCurvePoints = 88;

/** The keys a curve's points are on, as MIDI note numbers: A0 to C8. */
export const lowestKey = 21;
export const highestKey = 108;

/** A setting's name: dotted words, e.g. `string.gain` or `audio.bufferSize`. */
export const SettingName = Type.String({
    minLength: 1,
    maxLength: maxSettingNameLength,
    pattern: '^[A-Za-z][A-Za-z0-9]*(\\.[A-Za-z][A-Za-z0-9]*)*$',
});

/**
 * A curve: a setting that varies along the keyboard, as [key, value] points in order of key, keys
 * as MIDI note numbers. Between points the value follows a smooth curve through them (see
 * docs/web-api.md). Its setting checks the order and the values' range.
 */
export const CurveValue = Type.Array(
    Type.Tuple([Type.Integer({ minimum: lowestKey, maximum: highestKey }), Type.Number()]),
    { minItems: 1, maxItems: maxCurvePoints },
);
export type CurveValue = Type.Static<typeof CurveValue>;

/** One setting's value: a number, a text, a list of texts (e.g. MIDI input names), or a curve. */
export const SettingValue = Type.Union([
    Type.Number(),
    Type.String({ maxLength: maxSettingTextLength }),
    Type.Array(Type.String({ maxLength: maxSettingTextLength }), {
        maxItems: maxSettingListLength,
    }),
    CurveValue,
]);
export type SettingValue = Type.Static<typeof SettingValue>;

/** Settings by name, e.g. `{"string.gain": 0.5}`: every setting, or the ones to change. */
// The name pattern only picks which properties the value schema applies to, so other names are
// refused separately (additionalProperties), and their length is bounded with propertyNames.
export const SettingValues = Type.Record(SettingName, SettingValue, {
    maxProperties: maxSettings,
    additionalProperties: false,
    propertyNames: { maxLength: maxSettingNameLength },
});
export type SettingValues = Type.Static<typeof SettingValues>;

/** How one setting is described in the settings schema. */
export const SettingInfo = Type.Object({
    /** e.g. `string.gain` */
    name: SettingName,
    /** What kind of value it takes. */
    kind: Type.Union([
        Type.Literal('number'),
        Type.Literal('text'),
        Type.Literal('textList'),
        Type.Literal('curve'),
    ]),
    /** Numbers and curves: the smallest valid value. */
    min: Type.Optional(Type.Number()),
    /** Numbers and curves: the largest valid value. */
    max: Type.Optional(Type.Number()),
    /** e.g. `s` or `Hz`; empty when it has none. */
    unit: Type.String(),
    /** One line for people. */
    description: Type.String(),
    /** The built-in value. */
    defaultValue: SettingValue,
    /** Numbers only: whole numbers only. */
    integer: Type.Boolean(),
    /** Changing it reopens the audio or MIDI devices, with a short dropout. */
    restartsDevices: Type.Boolean(),
    /**
     * It's read when piano-lab starts and can't be changed while it runs: only in settings.toml,
     * with piano-lab stopped (e.g. `server.port`, which would move piano-lab's address).
     */
    startupOnly: Type.Boolean(),
    /**
     * Curves only: the two settings it replaces, a value at A0 and one at C8 (e.g.
     * `hammer.massLow` and `hammer.massHigh`), which a settings file written before curves may
     * still hold. Read into the curve, as a straight line on a log scale between them.
     */
    replaces: Type.Optional(Type.Tuple([SettingName, SettingName])),
    /** Texts only: the values it may take, when they're a fixed few (e.g. `local` or `network`). */
    choices: Type.Optional(
        Type.Array(Type.String({ maxLength: maxSettingTextLength }), {
            minItems: 1,
            maxItems: maxSettingListLength,
        }),
    ),
});
export type SettingInfo = Type.Static<typeof SettingInfo>;

/** The most presets piano-lab offers. */
export const maxPresets = 64;

/**
 * A preset: several settings chosen together and set at once, e.g. a whole piano's strings. Set it
 * by sending its `values` as a change.
 */
export const SettingsPreset = Type.Object({
    /** e.g. `concertGrand` */
    name: Type.String({ minLength: 1, maxLength: maxSettingNameLength }),
    /** For people, e.g. "Concert grand (Steinway D)". */
    title: Type.String(),
    /** Where it comes from, cited. */
    about: Type.String(),
    /** The settings it sets. */
    values: SettingValues,
});
export type SettingsPreset = Type.Static<typeof SettingsPreset>;
