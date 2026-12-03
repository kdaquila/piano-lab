// What each part of piano-lab can set in settings.toml, as data: its sections, and every setting
// with its kind, range and built-in value. The settings layer reads, checks and writes the file
// from schemas alone, so it knows nothing of what a setting means: the part that owns a section
// does. The audio service's schema comes from `piano-lab-audio schema`.

import { spawn } from 'node:child_process';
import { Type } from 'typebox';
import { Compile } from 'typebox/compile';
import {
    SettingInfo,
    SettingsPreset,
    type SettingValue,
    type SettingValues,
} from '@piano-lab/web-api';

/** One section of the settings file, e.g. `[string]`. */
export const SectionInfo = Type.Object({
    /** e.g. `string`; its settings are named `string.gain`, ... */
    name: Type.String({ minLength: 1 }),
    /** One line on what it's for, written above it in the file. */
    about: Type.String(),
    /** It sets up the audio or MIDI devices, not the piano. */
    devices: Type.Boolean(),
    /**
     * A name people may expect to set in this section but can't, e.g. `sampleRate` in
     * `[render]`; empty when there's none.
     */
    notSettable: Type.String(),
    /** Why `notSettable` can't be set here, for the message when the file tries. */
    notSettableReason: Type.String(),
    /** Names the section held in older versions but no longer uses, e.g. `bassInharmonicityA0`. */
    retired: Type.Array(Type.String({ minLength: 1 })),
    /** Why `retired` are no longer used, for the message when the file still has them. */
    retiredReason: Type.String(),
});
export type SectionInfo = Type.Static<typeof SectionInfo>;

/** One part's sections and settings, in the order the file lists them, and its presets. */
export const SettingsSchema = Type.Object({
    sections: Type.Array(SectionInfo),
    settings: Type.Array(SettingInfo),
    presets: Type.Array(SettingsPreset),
});
export type SettingsSchema = Type.Static<typeof SettingsSchema>;

const checkSchema = Compile(SettingsSchema);

/** A setting's section and its name within it: `string.gain` is `gain` in `[string]`. */
export function splitName(name: string): { section: string; key: string } {
    const dot = name.indexOf('.');
    return { section: name.slice(0, dot), key: name.slice(dot + 1) };
}

/** The settings in `values` that belong to `sections`: one part's settings. */
export function valuesIn(values: SettingValues, sections: ReadonlySet<string>): SettingValues {
    return Object.fromEntries(
        Object.entries(values).filter(([name]) => sections.has(splitName(name).section)),
    );
}

/** Every setting's built-in value, by name. */
export function builtInValues(schema: SettingsSchema): Map<string, SettingValue> {
    return new Map(schema.settings.map((info) => [info.name, info.defaultValue]));
}

/**
 * Reads a schema from JSON `text`. Returns why not when it isn't one, or when its settings don't
 * each belong to one of its sections.
 */
export function parseSchema(text: string): SettingsSchema | { problem: string } {
    let json: unknown;
    try {
        json = JSON.parse(text);
    } catch (error) {
        return { problem: `the settings schema isn't JSON: ${String(error)}` };
    }
    if (!checkSchema.Check(json)) {
        const first = checkSchema.Errors(json)[0];
        return {
            problem: `the settings schema isn't valid: ${first?.instancePath ?? ''} ${first?.message ?? ''}`,
        };
    }
    const sections = new Set(json.sections.map((section) => section.name));
    for (const info of json.settings) {
        const { section, key } = splitName(info.name);
        if (!sections.has(section) || key.length === 0 || key.includes('.')) {
            return { problem: `the settings schema's ${info.name} isn't in one of its sections` };
        }
    }
    const names = new Set(json.settings.map((info) => info.name));
    for (const preset of json.presets) {
        const unknown = Object.keys(preset.values).find((name) => !names.has(name));
        if (unknown !== undefined) {
            return {
                problem: `the settings schema's preset ${preset.name} sets ${unknown}, which isn't one of its settings`,
            };
        }
    }
    return json;
}

/** Several parts' schemas as one, in the order given: e.g. the web server's, then the audio service's. */
export function combineSchemas(...schemas: readonly SettingsSchema[]): SettingsSchema {
    return {
        sections: schemas.flatMap((schema) => schema.sections),
        settings: schemas.flatMap((schema) => schema.settings),
        presets: schemas.flatMap((schema) => schema.presets),
    };
}

/** How long `piano-lab-audio schema` may take, in milliseconds. It prints and exits at once. */
const schemaTimeoutMs = 10_000;

/** How many times `piano-lab-audio schema` is tried before giving up. */
const schemaTries = 3;

/**
 * The audio service's schema, from `<program> schema`, or why it couldn't be had. Tried up to
 * `schemaTries` times: a first run can be slow while antivirus checks the new program.
 */
export async function readAudioSchema(
    program: string,
): Promise<SettingsSchema | { problem: string }> {
    let result = await readAudioSchemaOnce(program);
    for (let tried = 1; tried < schemaTries && 'problem' in result; tried++) {
        result = await readAudioSchemaOnce(program);
    }
    return result;
}

/** One try of `readAudioSchema`. */
function readAudioSchemaOnce(program: string): Promise<SettingsSchema | { problem: string }> {
    return new Promise((resolve) => {
        const child = spawn(program, ['schema'], { stdio: ['ignore', 'pipe', 'pipe'] });
        const out: Buffer[] = [];
        const err: Buffer[] = [];
        child.stdout.on('data', (chunk: Buffer) => out.push(chunk));
        child.stderr.on('data', (chunk: Buffer) => err.push(chunk));
        let timedOut = false;
        const timer = setTimeout(() => {
            timedOut = true;
            child.kill();
        }, schemaTimeoutMs);
        child.on('error', (error) => {
            clearTimeout(timer);
            resolve({ problem: `couldn't run ${program}: ${error.message}` });
        });
        child.on('close', (code) => {
            clearTimeout(timer);
            if (timedOut) {
                resolve({
                    problem: `${program} schema didn't answer within ${String(schemaTimeoutMs / 1000)} s`,
                });
                return;
            }
            if (code !== 0) {
                const stderr = Buffer.concat(err).toString('utf8').trim();
                resolve({
                    problem: `${program} schema failed (exit code ${String(code)})${stderr ? `: ${stderr}` : ''}`,
                });
                return;
            }
            resolve(parseSchema(Buffer.concat(out).toString('utf8')));
        });
    });
}
