// The settings layer: reading settings.toml against a schema, writing it, saving over it without
// losing hand edits, changing settings by name, the store piano-lab runs with, and the settings
// `piano-lab render` hands the renderer. The schema is the audio service's own, as
// `piano-lab-audio schema` prints it (fixtures/settings-schema.json, checked against the program
// by the audio service's tests).

import { access, mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { readFileSync } from 'node:fs';
import * as fc from 'fast-check';
import { afterEach, describe, expect, it } from 'vitest';
import {
    highestKey,
    lowestKey,
    maxCurvePoints,
    type SettingValue,
    type SettingValues,
} from '@piano-lab/web-api';
import { takeSettingsOption } from '../src/commands.ts';
import { withChanges } from '../src/settings/changes.ts';
import {
    displayPath,
    loadSettings,
    pendingEnd,
    pendingSuffix,
    saveSettings,
    writeSafely,
} from '../src/settings/files.ts';
import { formatNumber, tomlNumber } from '../src/settings/format.ts';
import { parseSettings, type Loaded } from '../src/settings/reading.ts';
import { renderSettings } from '../src/settings/render.ts';
import {
    builtInValues,
    combineSchemas,
    parseSchema,
    type SettingsSchema,
} from '../src/settings/schema.ts';
import { portInFile, serverSchema } from '../src/settings/server-schema.ts';
import { noSchema, SettingsRefused, SettingsStore } from '../src/settings/store.ts';
import { settingsText, starterSettings } from '../src/settings/writing.ts';

const schema = (() => {
    const parsed = parseSchema(
        readFileSync(join(import.meta.dirname, 'fixtures', 'settings-schema.json'), 'utf8'),
    );
    if ('problem' in parsed) {
        throw new Error(parsed.problem);
    }
    return parsed;
})();
const builtIn = builtInValues(schema);

/** Settings read from `text`, which must be valid TOML. */
function parse(text: string): Loaded {
    const loaded = parseSettings(text, 'settings.toml', schema);
    if ('error' in loaded) {
        throw new Error(loaded.error);
    }
    return loaded;
}

/** The messages of `loaded`'s problems, optionally only those about device sections or not. */
function messages(loaded: Loaded, devices?: boolean): string[] {
    const deviceSections = new Set(schema.sections.filter((s) => s.devices).map((s) => s.name));
    return loaded.problems
        .filter(
            (problem) => devices === undefined || deviceSections.has(problem.section) === devices,
        )
        .map((problem) => problem.message);
}

/** `values` with `changes` made: built-in values unless given. */
function valuesWith(changes: Record<string, SettingValue>): Map<string, SettingValue> {
    return new Map([...builtIn, ...Object.entries(changes)]);
}

/** `text` with every commented-out setting (a line like "# name = value") uncommented. */
function uncommentSettings(text: string): string {
    return text
        .split('\n')
        .map((line) => {
            const equals = line.indexOf(' = ');
            const isSetting =
                line.startsWith('# ') && equals !== -1 && line.indexOf(' ', 2) === equals;
            return isSetting ? line.slice(2) : line;
        })
        .join('\n');
}

describe('parseSettings', () => {
    it('gives the built-in settings for an empty file', () => {
        const loaded = parse('');
        expect(loaded.problems).toEqual([]);
        expect(loaded.values).toEqual(builtIn);
    });

    it('merges settings over the built-ins', () => {
        const loaded = parse(`
# a comment
[tuning]
a4Hz = 442

[string]
releaseT60 = 1.5

[render]
maxBlock = 256

[audio]
type = "ASIO"
output = "Focusrite USB ASIO"
bufferSize = 128

[midi]
inputs = ["Digital Piano", "Pads"]
`);
        expect(loaded.problems).toEqual([]);
        expect(loaded.values).toEqual(
            valuesWith({
                'tuning.a4Hz': 442,
                'string.releaseT60': 1.5,
                'render.maxBlock': 256,
                'audio.type': 'ASIO',
                'audio.output': 'Focusrite USB ASIO',
                'audio.bufferSize': 128,
                'midi.inputs': ['Digital Piano', 'Pads'],
            }),
        );
    });

    it('reads dotted keys and inline tables like sections', () => {
        const loaded = parse('tuning.a4Hz = 432.5\nstring = { gain = 0.5 }\n');
        expect(loaded.problems).toEqual([]);
        expect(loaded.values.get('tuning.a4Hz')).toBe(432.5);
        expect(loaded.values.get('string.gain')).toBe(0.5);
    });

    it('reports unknown settings and sections in line order, and ignores them', () => {
        const loaded = parse(`[string]
gian = 0.5
[piano]
volume = 3
[render]
sampleRate = 44100
`);
        expect(messages(loaded)).toEqual([
            "settings.toml:2: unknown setting 'string.gian'; ignored",
            "settings.toml:3: unknown section or setting 'piano'; ignored",
            "settings.toml:6: render.sampleRate can't be set here: the audio device decides it (ask for one with audio.sampleRate), and 'piano-lab render --sample-rate' offline; ignored",
        ]);
        expect(loaded.values).toEqual(builtIn);
    });

    it('reports settings no longer used as such, and ignores them', () => {
        const loaded = parse(`[string]
bassInharmonicityA0 = 2e-4
bassInharmonicityFall = 3
attackT60 = 0.005
[hammer]
stiffness = [[21, 6800]]
`);
        expect(messages(loaded)).toEqual([
            "settings.toml:2: string.bassInharmonicityA0 is no longer used: the strings' stiffness now comes from their design (length, coreDiameter, woundStrings, windingDiameter, youngsModulus); ignored",
            "settings.toml:3: string.bassInharmonicityFall is no longer used: the strings' stiffness now comes from their design (length, coreDiameter, woundStrings, windingDiameter, youngsModulus); ignored",
            "settings.toml:4: string.attackT60 is no longer used: the hammer's strike now shapes each note's attack; ignored",
            'settings.toml:6: hammer.stiffness is no longer used: the felt now pushes back as K x^p (feltStiffness and feltExponent); ignored',
        ]);
        expect(loaded.values).toEqual(builtIn);
        // Written back without them.
        const written = settingsText(loaded.values, schema);
        expect(written).not.toContain('bassInharmonicity');
        expect(written).not.toContain('attackT60');
        expect(written).not.toMatch(/^stiffness/m);
    });

    it('reports an unknown section once, however it is written', () => {
        const loaded = parse('piano.volume = 3\n[piano.extra]\nx = 1\n');
        expect(messages(loaded)).toEqual([
            "settings.toml:1: unknown section or setting 'piano'; ignored",
        ]);
    });

    it('keeps the built-in value for a value of the wrong kind', () => {
        const loaded = parse(`[string]
gain = "loud"
[render]
maxBlock = -4
[audio]
output = 3
bufferSize = 64.5
[midi]
inputs = [
  "Digital Piano",
  2,
]
`);
        expect(messages(loaded, false)).toEqual([
            'settings.toml:2: string.gain: expected a number, found text; using the built-in value',
            'settings.toml:4: render.maxBlock: expected a whole number, 0 or more, found a negative whole number; using the built-in value',
        ]);
        expect(messages(loaded, true)).toEqual([
            'settings.toml:6: audio.output: expected text in quotes, found a whole number; using the built-in value',
            'settings.toml:7: audio.bufferSize: expected a whole number, 0 or more, found a number; using the built-in value',
            'settings.toml:11: midi.inputs: expected a list of names in quotes, like ["A", "B"], but entry 2 is a whole number; using the built-in value',
        ]);
        expect(loaded.values).toEqual(builtIn);
    });

    it("reports and ignores a section that isn't a table", () => {
        const loaded = parse('string = 3\nmidi = 4\n');
        expect(messages(loaded, false)).toEqual([
            'settings.toml:1: string: expected a section ([string]), found a whole number; ignored',
        ]);
        expect(messages(loaded, true)).toEqual([
            'settings.toml:2: midi: expected a section ([midi]), found a whole number; ignored',
        ]);
    });

    it('reports a setting written as a section', () => {
        const loaded = parse('[string.gain]\nx = 1\n');
        expect(messages(loaded)).toEqual([
            'settings.toml:1: string.gain: expected a number, found a section; using the built-in value',
        ]);
    });

    it("keeps device sections' problems apart from the piano's", () => {
        const loaded = parse('[audio]\nvolume = 2\n[tuning]\npitch = 1\n[extra]\n');
        expect(messages(loaded, true)).toEqual([
            "settings.toml:2: unknown setting 'audio.volume'; ignored",
        ]);
        expect(messages(loaded, false)).toEqual([
            "settings.toml:4: unknown setting 'tuning.pitch'; ignored",
            "settings.toml:5: unknown section or setting 'extra'; ignored",
        ]);
    });

    it("refuses text that isn't TOML, with its line and column", () => {
        const loaded = parseSettings('[string]\ngain = = 0.5\n', 'settings.toml', schema);
        expect('error' in loaded && loaded.error).toMatch(/^settings\.toml:2:8: /);
        expect(
            'error' in parseSettings('[string]\ngain = 1\ngain = 2\n', 'settings.toml', schema),
        ).toBe(true);
    });

    it('keeps the built-in value for one out of range, naming the line and setting', () => {
        const loaded = parse(
            '[string]\nreleaseT60 = -0.1\n[audio]\nsampleRate = 1\nbufferSize = 100000000000000000000\n',
        );
        expect(messages(loaded)).toEqual([
            'settings.toml:2: string.releaseT60: -0.1 s is outside 0.01-30 s; using the built-in value 0.25 s',
            'settings.toml:4: audio.sampleRate: 1 Hz is outside 8000-384000 Hz; using the built-in value 48000 Hz',
            'settings.toml:5: audio.bufferSize: 1e+20 samples is outside 0-8192 samples; using the built-in value 0 samples',
        ]);
        expect(loaded.values).toEqual(builtIn);
    });

    it('refuses texts and lists longer than the web API carries', () => {
        const loaded = parse(
            `[audio]\noutput = "${'x'.repeat(257)}"\n[midi]\ninputs = [${Array(65).fill('"a"').join(', ')}]\n`,
        );
        expect(messages(loaded)).toEqual([
            'settings.toml:2: audio.output: longer than 256 characters; using the built-in value',
            'settings.toml:4: midi.inputs: more than 64 names; using the built-in value',
        ]);
    });
});

describe('curves in the file', () => {
    it('reads [key, value] points, whole numbers or not', () => {
        const loaded = parse('[hammer]\nmass = [[21, 12.5], [60, 8], [108, 3.5]]\n');
        expect(messages(loaded)).toEqual([]);
        expect(loaded.values.get('hammer.mass')).toEqual([
            [21, 12.5],
            [60, 8],
            [108, 3.5],
        ]);
    });

    it('keeps the built-in curve for one that isn’t valid, saying why', () => {
        const cases: [string, string][] = [
            [
                '5',
                'expected a curve, a list of [key, value] points like [[21, 11], [108, 3.5]], found a whole number',
            ],
            [
                '[1, 2]',
                'expected a curve, a list of [key, value] points like [[21, 11], [108, 3.5]], but entry 1 is a whole number',
            ],
            [
                '[[21, "a"]]',
                'expected a curve, a list of [key, value] points like [[21, 11], [108, 3.5]], but entry 1 is text',
            ],
            ['[]', 'a curve needs at least one point'],
            ['[[21]]', "point 1 isn't a [key, value] pair"],
            ['[[21, 1, 2]]', "point 1 isn't a [key, value] pair"],
            ['[[21.5, 3]]', 'point 1 is at key 21.5, not a whole key'],
            ['[[20, 3]]', 'point 1 is at key 20, off the keyboard (21-108)'],
            ['[[60, 3], [40, 3]]', "point 2 is at key 40, not after point 1's key 60"],
            ['[[60, 3], [60, 4]]', "point 2 is at key 60, not after point 1's key 60"],
            ['[[60, 0.25]]', "point 1's value 0.25 g is outside 0.5-50 g"],
            ['[[60, nan]]', "point 1's value nan g is outside 0.5-50 g"],
            [
                `[${Array.from({ length: 89 }, (_, i) => `[${String(21 + i)}, 3]`).join(', ')}]`,
                'more than 88 points',
            ],
        ];
        for (const [given, problem] of cases) {
            const loaded = parse(`[hammer]\nmass = ${given}\n`);
            const builtInText = problem.startsWith('expected')
                ? ''
                : ' [[21, 10.71], [33, 10.02], [45, 10.2], [57, 9.889], [60, 9.739], [69, 9.132], [81, 8.019], [93, 6.698], [108, 5.786]]';
            expect(messages(loaded), given).toEqual([
                `settings.toml:2: hammer.mass: ${problem}; using the built-in value${builtInText}`,
            ]);
            expect(loaded.values.get('hammer.mass'), given).toEqual(builtIn.get('hammer.mass'));
        }
    });

    it('keeps the built-in curve for a count with a point between whole numbers', () => {
        const loaded = parse('[string]\nstrings = [[21, 1], [60, 2.5]]\n');
        expect(messages(loaded)).toEqual([
            "settings.toml:2: string.strings: point 2's value 2.5 strings isn't a whole number; using the built-in value [[21, 1], [28, 1], [29, 2], [33, 2], [34, 3]]",
        ]);
        expect(loaded.values.get('string.strings')).toEqual(builtIn.get('string.strings'));
        expect(
            parse('[string]\nstrings = [[21, 3], [108, 1]]\n').values.get('string.strings'),
        ).toEqual([
            [21, 3],
            [108, 1],
        ]);
    });

    it('reads the low and high settings a curve replaces as its ends, saying so', () => {
        const loaded = parse('[hammer]\nmassLow = 12\nmassHigh = 4\nstrikePositionHigh = 0.05\n');
        expect(messages(loaded)).toEqual([
            'settings.toml:2: hammer.massLow is now part of the curve hammer.mass: read as its value at A0',
            'settings.toml:3: hammer.massHigh is now part of the curve hammer.mass: read as its value at C8',
            'settings.toml:4: hammer.strikePositionHigh is now part of the curve hammer.strikePosition: read as its value at C8',
        ]);
        expect(loaded.values.get('hammer.mass')).toEqual([
            [21, 12],
            [108, 4],
        ]);
        // The end not given keeps the built-in curve's.
        expect(loaded.values.get('hammer.strikePosition')).toEqual([
            [21, 0.1077],
            [108, 0.05],
        ]);
        // Written back, it's the curve.
        const written = settingsText(loaded.values, schema);
        expect(written).toContain('\nmass = [[21, 12], [108, 4]]\n');
        expect(written).not.toContain('massLow');
        expect(parse(written).values).toEqual(loaded.values);
    });

    it('lets a curve in the file win over the settings it replaces, and checks them', () => {
        const loaded = parse(
            '[hammer]\nmassLow = 12\nmass = [[30, 5]]\nstrikePositionHigh = 0.9\nstrikePositionLow = "x"\n',
        );
        expect(messages(loaded)).toEqual([
            'settings.toml:2: hammer.massLow is now part of the curve hammer.mass, which this file sets; ignored',
            'settings.toml:4: hammer.strikePositionHigh: 0.9 is outside 0.02-0.5; ignored',
            'settings.toml:5: hammer.strikePositionLow: expected a number, found text; ignored',
        ]);
        expect(loaded.values.get('hammer.mass')).toEqual([[30, 5]]);

        // A curve the file sets but that isn't valid wins too: it's the built-in one, as it says.
        const refused = parse('[hammer]\nmass = [[21, 0]]\nmassLow = 12\n');
        expect(messages(refused)).toEqual([
            "settings.toml:2: hammer.mass: point 1's value 0 g is outside 0.5-50 g; using the built-in value [[21, 10.71], [33, 10.02], [45, 10.2], [57, 9.889], [60, 9.739], [69, 9.132], [81, 8.019], [93, 6.698], [108, 5.786]]",
            'settings.toml:3: hammer.massLow is now part of the curve hammer.mass, which this file sets; ignored',
        ]);
        expect(refused.values.get('hammer.mass')).toEqual(builtIn.get('hammer.mass'));
        expect(loaded.values.get('hammer.strikePosition')).toEqual(
            builtIn.get('hammer.strikePosition'),
        );
    });

    it('writes a curve as its points, with its range', () => {
        const written = settingsText(
            valuesWith({
                'hammer.mass': [
                    [40, 9],
                    [80, 4.25],
                ],
            }),
            schema,
        );
        expect(written).toContain(
            '# Mass of each hammer: heavier stays on the string longer, darker (0.5-50 g; [key, value] points, keys 21-108)\nmass = [[40, 9], [80, 4.25]]\n',
        );
        expect(written).toContain(
            '\n# feltExponent = [[21, 1.955], [33, 1.903], [36, 1.961], [45, 2.137], [57, 2.357], [60, 2.403], [69, 2.55], [81, 2.758], [84, 2.804], [93, 2.935], [108, 3.415]]\n',
        );
    });
});

describe('settingsText', () => {
    it('writes a starter file that sets nothing', () => {
        const loaded = parse(starterSettings(schema));
        expect(loaded.problems).toEqual([]);
        expect(loaded.values).toEqual(builtIn);
    });

    it('writes a starter file that, uncommented, is exactly the built-in settings', () => {
        const starter = starterSettings(schema);
        const uncommented = uncommentSettings(starter);
        expect(uncommented).not.toBe(starter);
        expect(uncommented).toContain('\na4Hz = 440\n');
        expect(uncommented).toContain('\nsilenceThreshold = 0.00001\n');
        expect(uncommented).toContain('\ntype = ""\n');
        expect(uncommented).toContain('\ninputs = []\n');
        const loaded = parse(uncommented);
        expect(loaded.problems).toEqual([]);
        expect(loaded.values).toEqual(builtIn);
    });

    it('describes each setting with its range', () => {
        const starter = starterSettings(schema);
        expect(starter).toContain(
            '# Pitch of A4; 440 Hz is standard concert pitch (380-500 Hz)\n# a4Hz = 440\n',
        );
        expect(starter).toContain('\n# The audio output piano-lab plays through\n[audio]\n');
        expect(starter).toContain('(1e-09-0.01)\n');
    });

    it('sets what differs from the built-ins, and reads back the same', () => {
        const current = valuesWith({
            'string.gain': 0.5,
            'tuning.a4Hz': 442,
            'audio.type': 'My "ASIO" \\ device\u0001',
            'midi.inputs': ['Digital Piano', 'Pads'],
        });
        const text = settingsText(current, schema);
        expect(text).toContain('\ngain = 0.5\n');
        expect(text).toContain('\na4Hz = 442\n');
        expect(text).toContain('\ntype = "My \\"ASIO\\" \\\\ device\\u0001"\n');
        expect(text).toContain('\n# releaseT60 = 0.25\n');
        expect(text).toContain('\ninputs = ["Digital Piano", "Pads"]\n');
        const loaded = parse(text);
        expect(loaded.problems).toEqual([]);
        expect(loaded.values).toEqual(current);
        expect(settingsText(loaded.values, schema)).toBe(text);
    });

    it('writes numbers too large for a TOML integer so they read back', () => {
        // Found by the C++ fuzzer of the settings file, before this layer replaced it: 5.6e20's
        // shortest text has no point, so it read back as an integer too large for TOML, and the
        // whole file failed to read.
        for (const big of [5.555555555555556e20, -9.3e18, 2 ** 53, 1e300]) {
            const text = tomlNumber(big);
            expect(text).not.toMatch(/^-?\d+$/);
            const loaded = parseSettings(`[string]\ngain = ${text}\n`, 'settings.toml', schema);
            expect('error' in loaded).toBe(false);
            expect(Number(text)).toBe(big);
        }
    });

    it('reads -0.0 as 0, so the file written for it reads back the same', () => {
        const loaded = parseSettings('[string]\ninharmonicity = -0.0\n', 'settings.toml', schema);
        if ('error' in loaded) throw new Error(loaded.error);
        expect(Object.is(loaded.values.get('string.inharmonicity'), 0)).toBe(true);
    });

    it('reads back whatever it writes, exactly', () => {
        const valueFor = (name: string): fc.Arbitrary<SettingValue> => {
            const info = schema.settings.find((s) => s.name === name);
            if (info?.kind === 'text') {
                return fc.string({ maxLength: 256, unit: 'grapheme' });
            }
            if (info?.kind === 'textList') {
                return fc.array(fc.string({ maxLength: 256, unit: 'grapheme' }), { maxLength: 64 });
            }
            const min = info?.min ?? 0;
            const max = info?.max ?? 1;
            if (info?.kind === 'curve') {
                return fc
                    .uniqueArray(fc.integer({ min: lowestKey, max: highestKey }), {
                        minLength: 1,
                        maxLength: maxCurvePoints,
                    })
                    .chain((keys) =>
                        fc.tuple(
                            ...keys
                                .toSorted((a, b) => a - b)
                                .map((key) =>
                                    fc.tuple(
                                        fc.constant(key),
                                        info.integer
                                            ? fc.integer({ min, max })
                                            : fc.double({ min, max, noNaN: true }),
                                    ),
                                ),
                        ),
                    );
            }
            return info?.integer
                ? fc.integer({ min, max })
                : fc
                      .double({ min, max, noNaN: true, noDefaultInfinity: true })
                      // -0 is 0, and is read back as 0 (e.g. touch.weight, which may be negative).
                      .map((value) => (Object.is(value, -0) ? 0 : value));
        };
        const arbitrary = fc.record(
            Object.fromEntries(schema.settings.map((info) => [info.name, valueFor(info.name)])),
        );
        fc.assert(
            fc.property(arbitrary, (changes) => {
                const values = valuesWith(changes);
                const text = settingsText(values, schema);
                const loaded = parse(text);
                expect(loaded.problems).toEqual([]);
                expect(loaded.values).toEqual(values);
                expect(settingsText(loaded.values, schema)).toBe(text);
            }),
        );
    });
});

describe('formatNumber', () => {
    it("writes numbers as C's %g does", () => {
        const cases: [number, string][] = [
            [0, '0'],
            [0.005, '0.005'],
            [0.0001, '0.0001'],
            [0.00001, '1e-05'],
            [48000, '48000'],
            [384000, '384000'],
            [1e6, '1e+06'],
            [999999.5, '1e+06'],
            [1e20, '1e+20'],
            [-0.1, '-0.1'],
            [1 / 3, '0.333333'],
            [1e300, '1e+300'],
        ];
        for (const [value, text] of cases) {
            expect(formatNumber(value), String(value)).toBe(text);
        }
    });
});

describe('the settings file', () => {
    let folder = '';
    afterEach(async () => {
        if (folder) {
            await rm(folder, { recursive: true, force: true });
        }
    });

    it('is read, with problems naming the file', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-settings-'));
        const file = join(folder, 'settings.toml');
        const missing = await loadSettings(file, schema);
        expect('error' in missing && missing.missing).toBe(true);

        await writeFile(file, '﻿[tuning]\na4Hz = 415\nnonsense = 1\n');
        const loaded = await loadSettings(file, schema);
        if ('error' in loaded) {
            throw new Error(loaded.error);
        }
        expect(loaded.values.get('tuning.a4Hz')).toBe(415);
        expect(loaded.problems.map((p) => p.message)).toEqual([
            `${displayPath(file)}:3: unknown setting 'tuning.nonsense'; ignored`,
        ]);

        await writeFile(file, Buffer.from([0x5b, 0xff, 0x5d]));
        const notText = await loadSettings(file, schema);
        expect('error' in notText && notText.error).toBe(`${displayPath(file)} isn't UTF-8 text`);
    });

    it("is replaced on saving, with a copy kept only of one piano-lab didn't write", async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-settings-'));
        const file = join(folder, 'settings.toml');
        const backup = `${file}.bak`;
        const save = async (values: Map<string, SettingValue>, lastKnown: string | undefined) => {
            const saved = await saveSettings(file, values, schema, lastKnown);
            if ('error' in saved) {
                throw new Error(saved.error);
            }
            return saved;
        };
        const exists = (path: string) =>
            readFile(path).then(
                () => true,
                () => false,
            );

        // No file yet: nothing to keep.
        const first = await save(builtIn, undefined);
        expect(first.backup).toBeUndefined();
        expect(await exists(backup)).toBe(false);

        // Its own file, unchanged since: replaced without a copy.
        const second = await save(valuesWith({ 'string.gain': 0.5 }), first.text);
        expect(second.backup).toBeUndefined();
        const reloaded = await loadSettings(file, schema);
        expect('values' in reloaded && reloaded.values.get('string.gain')).toBe(0.5);
        expect('text' in reloaded && reloaded.text).toBe(second.text);

        // Edited by hand since: copied first, exactly as it was.
        const edited = `${second.text}# my note\n`;
        await writeFile(file, edited);
        const third = await save(valuesWith({ 'string.gain': 0.75 }), second.text);
        expect(third.backup).toBe(backup);
        expect(await readFile(backup, 'utf8')).toBe(edited);

        // A value changed by hand in piano-lab's own format still counts as an edit.
        await rm(backup);
        await writeFile(file, third.text.replace('\ngain = 0.75\n', '\ngain = 0.8\n'));
        const fourth = await save(valuesWith({ 'string.gain': 0.75 }), third.text);
        expect(fourth.backup).toBe(backup);

        // A hand-written file read at startup: copied, since its comment would be lost.
        await writeFile(file, '[string]\ngain = 0.5 # quieter\n');
        const handWritten = await loadSettings(file, schema);
        if ('error' in handWritten) {
            throw new Error(handWritten.error);
        }
        await rm(backup);
        const fifth = await save(handWritten.values, handWritten.text);
        expect(fifth.backup).toBe(backup);

        // A file that isn't UTF-8: copied byte for byte.
        await rm(backup);
        const bytes = Buffer.from([0x5b, 0xff, 0x5d, 0x0a]);
        await writeFile(file, bytes);
        await save(builtIn, fifth.text);
        expect(await readFile(backup)).toEqual(bytes);
        expect(await readFile(file, 'utf8')).toBe(starterSettings(schema));
    });
});

describe('writeSafely', () => {
    let folder = '';
    afterEach(async () => {
        if (folder) {
            await rm(folder, { recursive: true, force: true });
        }
    });

    it('writes over a file another program keeps reading, leaving no copy behind', async () => {
        // Windows refuses to replace a file (rename another over it) while other programs read
        // it, as an editor, a virus scan or the search indexer do; writing it in place works.
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-safely-'));
        const file = join(folder, 'settings.toml');
        await writeFile(file, 'old');
        // Another program reading it every couple of milliseconds.
        const reader = setInterval(() => readFileSync(file, 'utf8'), 2);
        try {
            for (let i = 0; i < 50; i++) {
                expect(await writeSafely(file, `new ${String(i)}`)).toBeUndefined();
            }
        } finally {
            clearInterval(reader);
        }
        expect(await readFile(file, 'utf8')).toBe('new 49');
        await expect(access(file + pendingSuffix)).rejects.toThrow('ENOENT');
    });
});

describe('withChanges', () => {
    it('applies valid changes by name', () => {
        const changed = withChanges(
            builtIn,
            {
                'string.gain': 0.5,
                'render.maxBlock': 256,
                'audio.type': 'ASIO',
                'midi.inputs': ['Digital Piano', 'Pads'],
            },
            schema,
        );
        expect(changed).toEqual({
            values: valuesWith({
                'string.gain': 0.5,
                'render.maxBlock': 256,
                'audio.type': 'ASIO',
                'midi.inputs': ['Digital Piano', 'Pads'],
            }),
        });
    });

    it('refuses bad changes together, each with its reason', () => {
        const changed = withChanges(
            builtIn,
            {
                'string.gain': 20,
                'string.gian': 0.5,
                'tuning.a4Hz': 'high',
                'audio.sampleRate': 1,
                'audio.bufferSize': 64.5,
                'render.maxBlock': 0,
                'render.sampleRate': 44_100,
                'audio.output': 3,
                'midi.inputs': 'Pads',
            },
            schema,
        );
        expect(changed).toEqual({
            errors: [
                'audio.output: expected text, found a number',
                'audio.sampleRate: 1 Hz is outside 8000-384000 Hz',
                'audio.bufferSize: expected a whole number, 0 or more, found 64.5',
                'midi.inputs: expected a list of names, found text',
                'tuning.a4Hz: expected a number, found text',
                'string.gain: 20 is outside 0.001-10',
                'render.maxBlock: 0 samples is outside 1-8192 samples',
                "unknown setting 'render.sampleRate'",
                "unknown setting 'string.gian'",
            ],
        });
    });

    it("refuses numbers that can't be valid", () => {
        for (const bad of [-1, 1e300, Number.NaN, Number.POSITIVE_INFINITY]) {
            expect('errors' in withChanges(builtIn, { 'render.maxBlock': bad }, schema)).toBe(true);
            expect('errors' in withChanges(builtIn, { 'string.gain': bad }, schema)).toBe(true);
        }
        expect(withChanges(builtIn, { 'audio.bufferSize': 1e20 }, schema)).toEqual({
            errors: ['audio.bufferSize: 1e+20 samples is outside 0-8192 samples'],
        });
    });

    it('leaves the current values alone', () => {
        const current = valuesWith({ 'string.gain': 0.5 });
        withChanges(current, { 'string.gain': 0.75 }, schema);
        expect(current.get('string.gain')).toBe(0.5);
    });
});

describe('withChanges to curves', () => {
    it('applies a valid curve, and refuses one that isn’t, saying why', () => {
        const changed = withChanges(
            builtIn,
            {
                'hammer.mass': [
                    [21, 12],
                    [108, 3],
                ],
            },
            schema,
        );
        expect('values' in changed && changed.values.get('hammer.mass')).toEqual([
            [21, 12],
            [108, 3],
        ]);
        const refused = (value: SettingValue) => {
            const result = withChanges(builtIn, { 'hammer.mass': value }, schema);
            return 'errors' in result ? result.errors : [];
        };
        expect(refused(5)).toEqual([
            'hammer.mass: expected a curve, a list of [key, value] points, found a number',
        ]);
        expect(refused(['a'])).toEqual([
            'hammer.mass: expected a curve, a list of [key, value] points, found a list',
        ]);
        expect(refused([])).toEqual(['hammer.mass: a curve needs at least one point']);
        expect(
            refused([
                [60, 3],
                [50, 3],
            ]),
        ).toEqual(["hammer.mass: point 2 is at key 50, not after point 1's key 60"]);
        expect(refused([[60, 80]])).toEqual([
            "hammer.mass: point 1's value 80 g is outside 0.5-50 g",
        ]);
        const lists = withChanges(builtIn, { 'midi.inputs': [[21, 3]] }, schema);
        expect('errors' in lists && lists.errors).toEqual([
            'midi.inputs: expected a list of names, found a curve',
        ]);
    });
});

describe('parseSchema', () => {
    it('refuses a schema whose settings are outside its sections', () => {
        const broken: SettingsSchema = { ...schema, sections: schema.sections.slice(1) };
        expect(parseSchema(JSON.stringify(broken))).toEqual({
            problem: "the settings schema's audio.type isn't in one of its sections",
        });
        expect('problem' in parseSchema('{')).toBe(true);
        expect('problem' in parseSchema('{"sections":[]}')).toBe(true);
    });

    it('refuses a preset that sets something that isn’t one of its settings, or out of range', () => {
        const preset = (values: SettingValues): SettingsSchema => ({
            ...schema,
            presets: [{ name: 'odd', title: 'Odd', about: '', values }],
        });
        expect(parseSchema(JSON.stringify(preset({ 'string.gian': 1 })))).toEqual({
            problem: "the settings schema's preset odd isn't valid: unknown setting 'string.gian'",
        });
        expect(parseSchema(JSON.stringify(preset({ 'string.woundStrings': 200 })))).toEqual({
            problem:
                "the settings schema's preset odd isn't valid: string.woundStrings: 200 keys is outside 0-88 keys",
        });
    });
});

/** A log that keeps what it's given. */
function memoryLog() {
    const lines: string[] = [];
    return {
        lines,
        info: (message: string) => lines.push(`info: ${message}`),
        warn: (message: string) => lines.push(`warn: ${message}`),
        error: (message: string) => lines.push(`error: ${message}`),
    };
}

describe('SettingsStore', () => {
    let folder = '';
    afterEach(async () => {
        if (folder) {
            await rm(folder, { recursive: true, force: true });
        }
    });

    /** A store on a file in a new folder, applying changes as asked, saving (and retrying) after 20 ms. */
    async function store(
        text: string | undefined,
        apply: (changes: SettingValues) => Promise<SettingValues> = (changes) =>
            Promise.resolve(changes),
    ) {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        if (text !== undefined) {
            await writeFile(file, text);
        }
        const log = memoryLog();
        const opened = await SettingsStore.open({
            file,
            schema,
            log,
            apply,
            saveDelayMs: 20,
            retryDelayMs: 20,
        });
        return { settings: opened, file, log };
    }

    it('writes the starter file when there is none, and uses the built-ins', async () => {
        const { settings, file, log } = await store(undefined);
        expect(await readFile(file, 'utf8')).toBe(starterSettings(schema));
        expect(log.lines).toEqual([
            `info: wrote a settings file listing every setting: ${displayPath(file)}`,
        ]);
        expect(settings.values()).toEqual(Object.fromEntries(builtIn));
    });

    it('reads the file, logging each problem, and gives each part its sections', async () => {
        const { settings, file, log } = await store(
            '[string]\ngain = 0.5\ngian = 1\n[midi]\ninputs = ["Pads"]\n',
        );
        expect(log.lines).toEqual([
            `info: settings: ${displayPath(file)}`,
            `warn: ${displayPath(file)}:3: unknown setting 'string.gian'; ignored`,
        ]);
        expect(settings.values()['string.gain']).toBe(0.5);
        expect(settings.valuesOf(new Set(['midi']))).toEqual({ 'midi.inputs': ['Pads'] });
        expect(settings.schema).toBe(schema.settings);
    });

    it("uses the built-ins for a file that can't be read, and keeps it on the first save", async () => {
        const { settings, file, log } = await store('[string\n');
        expect(log.lines).toHaveLength(1);
        // The parser places an unclosed `[string` where the file ends.
        expect(log.lines[0]).toBe(
            `error: ${displayPath(file)}:2:1: Unterminated table-key; using the built-in settings`,
        );
        expect(settings.values()).toEqual(Object.fromEntries(builtIn));
        await settings.change({ 'string.gain': 0.5 });
        await settings.flush();
        expect(await readFile(`${file}.bak`, 'utf8')).toBe('[string\n');
        expect(log.lines.at(-1)).toContain('had changed outside piano-lab; kept it as');
    });

    it('checks changes first, applies them, and saves them a moment after the last', async () => {
        const applied: SettingValues[] = [];
        const { settings, file } = await store(undefined, (changes) => {
            applied.push(changes);
            return Promise.resolve({ ...settings.values(), ...changes });
        });
        expect(settings.check({ 'string.gain': 70 })).toBe('string.gain: 70 is outside 0.001-10');
        await expect(settings.change({ 'string.gain': 70 })).rejects.toBeInstanceOf(
            SettingsRefused,
        );
        expect(applied).toEqual([]);

        await settings.change({ 'string.gain': 0.4 });
        await settings.change({ 'string.gain': 0.5 });
        expect(applied).toEqual([{ 'string.gain': 0.4 }, { 'string.gain': 0.5 }]);
        expect(settings.values()['string.gain']).toBe(0.5);
        expect(await readFile(file, 'utf8')).toBe(starterSettings(schema)); // not yet
        await new Promise((resolve) => setTimeout(resolve, 100));
        const saved = await readFile(file, 'utf8');
        expect(saved).toContain('\ngain = 0.5\n');
        // Its own file since, so the next save keeps no copy.
        await settings.change({ 'string.gain': 0.6 });
        await settings.flush();
        expect(await readFile(file, 'utf8')).toContain('\ngain = 0.6\n');
        await expect(readFile(`${file}.bak`)).rejects.toThrow('ENOENT');
    });

    /** A store opened on `file`, with what it logged. */
    async function openOn(file: string) {
        const log = memoryLog();
        const apply = (changes: SettingValues) => Promise.resolve(changes);
        return { settings: await SettingsStore.open({ file, schema, log, apply }), log };
    }

    it('finishes a save that was cut off, leaving an older .bak alone', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        const whole = settingsText(valuesWith({ 'string.gain': 0.5 }), schema);
        // Cut off while writing the file itself: the copy is whole, the file is its start.
        await writeFile(file, whole.slice(0, whole.indexOf('[string]')));
        await writeFile(file + pendingSuffix, whole + pendingEnd);
        // An earlier copy of the user's hand edits, which the half-written file mustn't replace.
        await writeFile(`${file}.bak`, '# my own edits\n');
        const { settings, log } = await openOn(file);
        expect(settings.values()['string.gain']).toBe(0.5);
        expect(await readFile(file, 'utf8')).toBe(whole);
        expect(await readFile(`${file}.bak`, 'utf8')).toBe('# my own edits\n');
        await expect(access(file + pendingSuffix)).rejects.toThrow('ENOENT');
        expect(log.lines[0]).toBe(
            `warn: piano-lab stopped in the middle of saving ${displayPath(file)} last time; finished the save from ${displayPath(file + pendingSuffix)}`,
        );
    });

    it('keeps a file edited by hand since the cut-off save as .bak, then finishes it', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        const whole = settingsText(valuesWith({ 'string.gain': 0.5 }), schema);
        await writeFile(file, '# edited while piano-lab was stopped\n[string]\ngain = 0.1\n');
        await writeFile(file + pendingSuffix, whole + pendingEnd);
        const { settings, log } = await openOn(file);
        expect(settings.values()['string.gain']).toBe(0.5);
        expect(await readFile(`${file}.bak`, 'utf8')).toContain('edited while piano-lab');
        expect(log.lines[0]).toContain(`; kept what it held as ${displayPath(`${file}.bak`)}`);
    });

    it('finishes a save written by another version of piano-lab, exactly as written', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        // A setting this version doesn't know, as after an update that removed it.
        const other = `${settingsText(valuesWith({ 'string.gain': 0.5 }), schema)}\n[old]\nthing = 1\n`;
        await writeFile(file, other.slice(0, 30));
        await writeFile(file + pendingSuffix, other + pendingEnd);
        const { settings, log } = await openOn(file);
        expect(await readFile(file, 'utf8')).toBe(other);
        expect(settings.values()['string.gain']).toBe(0.5);
        expect(log.lines.some((line) => line.includes("unknown section or setting 'old'"))).toBe(
            true,
        );
    });

    it('drops a copy that was cut off itself, and reads the file as it is', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        const current = settingsText(valuesWith({ 'string.gain': 0.4 }), schema);
        const next = settingsText(valuesWith({ 'string.gain': 0.5 }), schema);
        await writeFile(file, current);
        // Cut off while writing the copy: the file itself was never touched.
        await writeFile(file + pendingSuffix, next.slice(0, next.length - 20));
        const log = memoryLog();
        const apply = (changes: SettingValues) => Promise.resolve(changes);
        const settings = await SettingsStore.open({ file, schema, log, apply });
        expect(settings.values()['string.gain']).toBe(0.4);
        expect(await readFile(file, 'utf8')).toBe(current);
        await expect(access(file + pendingSuffix)).rejects.toThrow('ENOENT');
        await expect(access(`${file}.bak`)).rejects.toThrow('ENOENT');
        expect(log.lines).toEqual([`info: settings: ${displayPath(file)}`]);
    });

    it('keeps trying a save that failed, logging it once, until it works', async () => {
        const { settings, file, log } = await store(undefined);
        // Something the file can't replace, for now: a folder in its place.
        await rm(file);
        await mkdir(file);
        await settings.change({ 'string.gain': 0.5 });
        await settings.flush();
        const failed = log.lines.filter((line) => line.startsWith('error: settings not saved'));
        expect(failed).toHaveLength(1);
        expect(failed[0]).toContain('; trying again');
        await rm(file, { recursive: true });
        await expect
            .poll(() => log.lines.at(-1), { timeout: 10_000 })
            .toBe(`info: settings saved to ${displayPath(file)} after all`);
        expect(await readFile(file, 'utf8')).toContain('\ngain = 0.5\n');
        expect(log.lines.filter((line) => line.startsWith('error'))).toHaveLength(1);
    }, 20_000);

    it('changes nothing when the part refuses, and saves nothing', async () => {
        const { settings, file } = await store(undefined, () =>
            Promise.reject(new Error('no such device: Speakers 2')),
        );
        await expect(settings.change({ 'audio.output': 'Speakers 2' })).rejects.toThrow(
            'no such device',
        );
        expect(settings.values()['audio.output']).toBe('');
        await settings.flush();
        expect(await readFile(file, 'utf8')).toBe(starterSettings(schema));
    });

    it('records only settings it knows, and only real changes', async () => {
        const { settings, file } = await store(undefined);
        settings.record({ 'string.gain': 1, 'midi.inputs': [], 'other.thing': 3 });
        await settings.flush();
        expect(await readFile(file, 'utf8')).toBe(starterSettings(schema));
        expect('other.thing' in settings.values()).toBe(false);
    });

    it('leaves the file alone without a schema, and refuses changes, saying why', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-store-'));
        const file = join(folder, 'settings.toml');
        await writeFile(file, '[string]\ngain = 0.5\n');
        const settings = await SettingsStore.open({
            file,
            schema: undefined,
            log: memoryLog(),
            apply: (changes) => Promise.resolve(changes),
        });
        expect(settings.values()).toEqual({});
        expect(settings.check({ 'string.gain': 0.75 })).toBe(noSchema);
        await expect(settings.change({ 'string.gain': 0.75 })).rejects.toThrow(noSchema);
        settings.record({ 'string.gain': 0.75 });
        await settings.flush();
        expect(await readFile(file, 'utf8')).toBe('[string]\ngain = 0.5\n');
    });
});

describe('renderSettings', () => {
    let folder = '';
    afterEach(async () => {
        if (folder) {
            await rm(folder, { recursive: true, force: true });
        }
    });

    it("uses the install folder's settings, naming the file, without the devices' problems", async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        expect(await renderSettings(undefined, install, schema)).toEqual({
            source: '',
            values: Object.fromEntries(builtIn),
            warnings: [],
        });

        // The device sections don't matter to a render, so their problems aren't reported.
        await writeFile(
            install,
            '[tuning]\na4Hz = 415\n[audio]\ntype = "ASIO"\nbufferSize = 64.5\n[x]\n',
        );
        const tuned = await renderSettings(undefined, install, schema);
        expect(tuned).toEqual({
            source: displayPath(install),
            values: { ...Object.fromEntries(builtIn), 'tuning.a4Hz': 415, 'audio.type': 'ASIO' },
            warnings: [`${displayPath(install)}:6: unknown section or setting 'x'; ignored`],
        });
    });

    it("reads a cut-off save's settings from its copy, writing nothing", async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        const whole = settingsText(valuesWith({ 'tuning.a4Hz': 415 }), schema);
        await writeFile(install, whole.slice(0, 40));
        await writeFile(install + pendingSuffix, whole + pendingEnd);
        const settings = await renderSettings(undefined, install, schema);
        expect(settings).toMatchObject({
            source: displayPath(install + pendingSuffix),
            warnings: [],
        });
        expect('values' in settings && settings.values['tuning.a4Hz']).toBe(415);
        expect(await readFile(install, 'utf8')).toBe(whole.slice(0, 40));
        expect(await readFile(install + pendingSuffix, 'utf8')).toBe(whole + pendingEnd);
    });

    it('uses a file named with --settings instead', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        const quiet = join(folder, 'quiet.toml');
        await writeFile(install, '[string]\ngain = 0.5\n');
        await writeFile(quiet, '[string]\ngain = 0.01\nloudness = 3\n');
        const chosen = await renderSettings(quiet, install, schema);
        expect(chosen).toMatchObject({
            source: displayPath(quiet),
            values: { 'string.gain': 0.01 },
            warnings: [`${displayPath(quiet)}:3: unknown setting 'string.loudness'; ignored`],
        });
    });

    it("refuses a --settings file that can't be used", async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        const missing = await renderSettings(join(folder, 'missing.toml'), install, schema);
        expect('error' in missing && missing.error).toMatch(
            /^--settings: couldn't read .*missing\.toml: it doesn't exist$/,
        );
        const broken = join(folder, 'broken.toml');
        await writeFile(broken, '[string\n');
        const notToml = await renderSettings(broken, install, schema);
        expect('error' in notToml && notToml.error).toBe(
            `--settings: ${displayPath(broken)}:2:1: Unterminated table-key`,
        );
    });

    it('warns of a broken install settings file, and uses the built-ins', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        await writeFile(install, '[string\n');
        const settings = await renderSettings(undefined, install, schema);
        expect(settings).toMatchObject({ source: '', values: Object.fromEntries(builtIn) });
        expect('warnings' in settings && settings.warnings).toHaveLength(1);
        expect('warnings' in settings && settings.warnings[0]).toMatch(
            /; using the built-in settings$/,
        );
    });
});

describe("the web server's settings", () => {
    const everyPart = combineSchemas(serverSchema, schema);
    let folder = '';
    afterEach(async () => {
        if (folder) {
            await rm(folder, { recursive: true, force: true });
        }
    });

    it("are read from [server], keeping the built-in value for one that isn't a choice", () => {
        const loaded = parseSettings(
            '[server]\nlisten = "network"\nport = 5000\n',
            'settings.toml',
            everyPart,
        );
        expect('values' in loaded && loaded.values.get('server.listen')).toBe('network');
        expect('values' in loaded && loaded.values.get('server.port')).toBe(5000);

        const odd = parseSettings('[server]\nlisten = "lan"\n', 'settings.toml', everyPart);
        expect('values' in odd && odd.values.get('server.listen')).toBe('local');
        expect('problems' in odd && odd.problems.map((problem) => problem.message)).toEqual([
            `settings.toml:2: server.listen: "lan" isn't "local" or "network"; using the built-in value "local"`,
        ]);
    });

    it('come first in the starter file, with their choices', () => {
        const starter = starterSettings(everyPart);
        expect(starter.indexOf('[server]')).toBeLessThan(starter.indexOf('[string]'));
        expect(starter).toContain('("local" or "network")\n# listen = "local"\n');
        expect(starter).toContain('(1-65535)\n# port = 4440\n');
    });

    it('change by name, but the port only in the file', () => {
        expect(withChanges(new Map(), { 'server.listen': 'network' }, everyPart)).toEqual({
            values: new Map([['server.listen', 'network']]),
        });
        expect(
            withChanges(new Map(), { 'server.listen': 'lan', 'server.port': 5000 }, everyPart),
        ).toEqual({
            errors: [
                `server.listen: "lan" isn't "local" or "network"`,
                'server.port is read when piano-lab starts: change it in settings.toml while piano-lab is stopped',
            ],
        });
    });

    it('give `stop` and `status` the port, quietly', async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-port-'));
        const file = join(folder, 'settings.toml');
        expect(await portInFile(file)).toBe(4440);
        await writeFile(file, '[server]\nport = 5000\n[string]\nloudness = 3\n');
        expect(await portInFile(file)).toBe(5000);
        await writeFile(file, '[server]\nport = 0\n');
        expect(await portInFile(file)).toBe(4440);
        await writeFile(file, '[server\n');
        expect(await portInFile(file)).toBe(4440);
        // A save that was cut off is read from its copy, as piano-lab's next start would.
        const whole = settingsText(new Map([['server.port', 5001]]), everyPart);
        await writeFile(file, whole.slice(0, 40));
        await writeFile(file + pendingSuffix, whole + pendingEnd);
        expect(await portInFile(file)).toBe(5001);
    });

    it("aren't a render's: neither passed to it nor warned of", async () => {
        folder = await mkdtemp(join(tmpdir(), 'piano-lab-render-'));
        const install = join(folder, 'settings.toml');
        await writeFile(install, '[server]\nlisten = "lan"\nport = 0\n[string]\ngain = 0.5\n');
        expect(await renderSettings(undefined, install, schema)).toEqual({
            source: displayPath(install),
            values: { ...Object.fromEntries(builtIn), 'string.gain': 0.5 },
            warnings: [],
        });
    });
});

describe('takeSettingsOption', () => {
    it("takes out --settings and its file, leaving the renderer's arguments", () => {
        expect(takeSettingsOption(['in.mid', '--settings', 'bright.toml', '-o', 'x.wav'])).toEqual({
            rest: ['in.mid', '-o', 'x.wav'],
            file: 'bright.toml',
        });
        expect(takeSettingsOption(['in.mid'])).toEqual({ rest: ['in.mid'], file: undefined });
        expect(takeSettingsOption(['in.mid', '--settings'])).toEqual({
            error: '--settings needs a file name',
        });
        expect(takeSettingsOption(['--settings', 'a.toml', '--settings', 'b.toml'])).toEqual({
            error: '--settings can only be given once',
        });
    });
});
