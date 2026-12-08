// Reading settings.toml: what it sets, merged over the built-in values, checked against the
// schema. The one place that uses the TOML parser (toml-eslint-parser, chosen because it gives
// the line of every key and value, so each problem names its line).

import { parseTOML, type AST } from 'toml-eslint-parser';
import {
    highestKey,
    lowestKey,
    maxSettingListLength,
    maxSettingTextLength,
    type CurveValue,
    type SettingInfo,
    type SettingValue,
} from '@piano-lab/web-api';
import { curveProblem, curveText, isCurve } from './curves.ts';
import { formatNumber } from './format.ts';
import { builtInValues, type SectionInfo, type SettingsSchema } from './schema.ts';

/** Something in the file that was skipped or fixed. */
export interface Problem {
    /** The line it's on, from 1. */
    line: number;
    /** The section it's about; empty when it's about the file as a whole (e.g. an unknown section). */
    section: string;
    /** For people, starting with the file and line, e.g. "settings.toml:4: unknown setting 'string.gian'; ignored". */
    message: string;
}

/** Settings read from a file. */
export interface Loaded {
    /** Every setting in the schema, by name: what the file sets, or else the built-in value. */
    values: Map<string, SettingValue>;
    /** The text that was read, without a byte-order mark. */
    text: string;
    /** What was skipped or fixed, in the order of the file. Empty: read exactly as written. */
    problems: Problem[];
}

/** One thing the file sets: a value, or a table (a `[section]`, a dotted key's parent, or `{ ... }`). */
interface Entry {
    /** Its full key, e.g. ["string", "gain"]. */
    path: string[];
    /** The line its key is on. */
    line: number;
    /** The value; nothing for a table. */
    value?: AST.TOMLContentNode;
    /** For a table: whether it's an array of tables (`[[name]]`). */
    arrayOfTables?: boolean;
}

/** A key's parts: `tuning.a4Hz` is ["tuning", "a4Hz"]. */
function keyParts(key: AST.TOMLKey): string[] {
    return key.keys.map((part) => (part.type === 'TOMLBare' ? part.name : part.value));
}

/** Everything the file sets, with dotted keys and inline tables spelt out, in the file's order. */
function entriesOf(program: AST.TOMLProgram): Entry[] {
    const entries: Entry[] = [];
    const visit = (path: string[], line: number, value: AST.TOMLContentNode) => {
        if (value.type !== 'TOMLInlineTable') {
            entries.push({ path, line, value });
            return;
        }
        entries.push({ path, line });
        for (const pair of value.body) {
            visit([...path, ...keyParts(pair.key)], pair.loc.start.line, pair.value);
        }
    };
    for (const node of program.body[0]?.body ?? []) {
        if (node.type === 'TOMLKeyValue') {
            const path = keyParts(node.key);
            // Each dotted key's parent is a table: `string.gain = 1` declares `string`.
            for (let length = 1; length < path.length; length += 1) {
                entries.push({ path: path.slice(0, length), line: node.loc.start.line });
            }
            visit(path, node.loc.start.line, node.value);
            continue;
        }
        const path = keyParts(node.key);
        entries.push({ path, line: node.loc.start.line, arrayOfTables: node.kind === 'array' });
        for (const pair of node.body) {
            visit([...path, ...keyParts(pair.key)], pair.loc.start.line, pair.value);
        }
    }
    return entries;
}

/** What kind of value `node` holds, as people would say it. */
function describe(node: AST.TOMLContentNode): string {
    if (node.type === 'TOMLArray') {
        return 'a list';
    }
    if (node.type === 'TOMLInlineTable') {
        return 'a section';
    }
    switch (node.kind) {
        case 'string':
            return 'text';
        case 'integer':
            return node.bigint < 0n ? 'a negative whole number' : 'a whole number';
        case 'float':
            return 'a number';
        case 'boolean':
            return 'true or false';
        default:
            return 'a date or time';
    }
}

/** What a setting must be, for messages. */
function expectation(info: SettingInfo): string {
    switch (info.kind) {
        case 'number':
            return info.integer ? 'a whole number, 0 or more' : 'a number';
        case 'text':
            return 'text in quotes';
        case 'textList':
            return 'a list of names in quotes, like ["A", "B"]';
        case 'curve':
            return 'a curve, a list of [key, value] points like [[21, 11], [108, 3.5]]';
    }
}

/** Where a value doesn't fit its setting: the node at fault, and for a list which entry (from 1). */
interface Mismatch {
    node: AST.TOMLContentNode;
    entry?: number;
}

/** The value `node` gives the setting `info`, or what doesn't fit. Only checks the kind. */
function readValue(info: SettingInfo, node: AST.TOMLContentNode): SettingValue | Mismatch {
    switch (info.kind) {
        case 'number':
            if (node.type !== 'TOMLValue') {
                return { node };
            }
            if (node.kind === 'integer') {
                return info.integer && node.bigint < 0n ? { node } : Number(node.bigint);
            }
            if (node.kind !== 'float' || info.integer) {
                return { node };
            }
            // -0.0 reads as 0: no setting tells them apart, and the file is written with 0.
            // (Found by the settings-file fuzz test.)
            return node.value === 0 ? 0 : node.value;
        case 'text':
            return node.type === 'TOMLValue' && node.kind === 'string' ? node.value : { node };
        case 'textList': {
            if (node.type !== 'TOMLArray') {
                return { node };
            }
            const names: string[] = [];
            for (const [index, entry] of node.elements.entries()) {
                if (entry.type !== 'TOMLValue' || entry.kind !== 'string') {
                    return { node: entry, entry: index + 1 };
                }
                names.push(entry.value);
            }
            return names;
        }
        case 'curve': {
            if (node.type !== 'TOMLArray') {
                return { node };
            }
            const points: number[][] = [];
            for (const [index, entry] of node.elements.entries()) {
                if (entry.type !== 'TOMLArray') {
                    return { node: entry, entry: index + 1 };
                }
                const point: number[] = [];
                for (const part of entry.elements) {
                    if (part.type !== 'TOMLValue') {
                        return { node: part, entry: index + 1 };
                    }
                    if (part.kind === 'integer') {
                        point.push(Number(part.bigint));
                    } else if (part.kind === 'float') {
                        point.push(part.value === 0 ? 0 : part.value);
                    } else {
                        return { node: part, entry: index + 1 };
                    }
                }
                points.push(point);
            }
            // Its shape (pairs) is checked with the rest of the curve.
            return points as CurveValue;
        }
    }
}

/** A number for the setting `info`, for people: counts in full, other numbers as `formatNumber`. */
export function numberText(info: SettingInfo, value: number): string {
    return info.integer && Number.isSafeInteger(value) ? String(value) : formatNumber(value);
}

/** The setting's unit, with a space before it; empty when it has none. */
export function unitSuffix(info: SettingInfo): string {
    return info.unit ? ` ${info.unit}` : '';
}

/** Says that `value` is out of the setting's range, e.g. "string.gain: 20 is outside 0.001-10". */
export function outOfRange(info: SettingInfo, value: number): string {
    const unit = unitSuffix(info);
    const min = numberText(info, info.min ?? -Infinity);
    const max = numberText(info, info.max ?? Infinity);
    return `${info.name}: ${numberText(info, value)}${unit} is outside ${min}-${max}${unit}`;
}

/** A setting's choices, for people: `"local" or "network"`. */
export function choicesText(choices: readonly string[]): string {
    const quoted = choices.map((choice) => JSON.stringify(choice));
    return quoted.length > 1
        ? `${quoted.slice(0, -1).join(', ')} or ${quoted.at(-1) ?? ''}`
        : quoted.join('');
}

/** Says that `value` isn't one of the setting's choices, e.g. `server.listen: "lan" isn't "local" or "network"`. */
export function notAChoice(info: SettingInfo, value: string): string {
    return `${info.name}: ${JSON.stringify(value)} isn't ${choicesText(info.choices ?? [])}`;
}

/** Whether `value` is one of the setting's choices, when it has some. */
export function isAChoice(info: SettingInfo, value: string): boolean {
    return info.choices === undefined || info.choices.includes(value);
}

/** Whether `value` is in the setting's range (never NaN). */
export function inRange(info: SettingInfo, value: number): boolean {
    return value >= (info.min ?? -Infinity) && value <= (info.max ?? Infinity);
}

/**
 * What's wrong with a value of the right kind, or nothing: a number out of range, or a text or
 * list longer than the web API carries. Without the setting's name.
 */
function problemWithValue(info: SettingInfo, value: SettingValue): string | undefined {
    if (info.kind === 'curve') {
        const problem = curveProblem(info, value as CurveValue);
        const builtIn = isCurve(info.defaultValue) ? ` ${curveText(info.defaultValue)}` : '';
        return problem === undefined
            ? undefined
            : `${info.name}: ${problem}; using the built-in value${builtIn}`;
    }
    if (typeof value === 'number') {
        if (!inRange(info, value)) {
            const builtIn = info.defaultValue;
            const fallback =
                typeof builtIn === 'number'
                    ? ` ${numberText(info, builtIn)}${unitSuffix(info)}`
                    : '';
            return `${outOfRange(info, value)}; using the built-in value${fallback}`;
        }
        return undefined;
    }
    if (typeof value === 'string' && !isAChoice(info, value)) {
        return `${notAChoice(info, value)}; using the built-in value ${JSON.stringify(info.defaultValue)}`;
    }
    const texts = typeof value === 'string' ? [value] : (value as string[]);
    if (texts.some((text) => text.length > maxSettingTextLength)) {
        return `${info.name}: longer than ${String(maxSettingTextLength)} characters; using the built-in value`;
    }
    if (texts.length > maxSettingListLength) {
        return `${info.name}: more than ${String(maxSettingListLength)} names; using the built-in value`;
    }
    return undefined;
}

/**
 * Reads the settings curves replace (`oldValues`, e.g. `hammer.massLow = 11`) into their curves
 * in `values`: a value at A0 and one at C8, so a straight line between them on a log scale as
 * before. One left out is the built-in curve's value at that end. A curve the file sets itself
 * wins. Each is reported, so people know the file has changed.
 */
function readReplacedSettings(
    oldValues: ReadonlyMap<string, { line: number; node: AST.TOMLContentNode }>,
    replaced: ReadonlyMap<string, { curve: SettingInfo; end: 0 | 1 }>,
    setInFile: ReadonlySet<string>,
    values: Map<string, SettingValue>,
    report: (line: number, section: string, message: string) => void,
): void {
    const ends = ['A0', 'C8'];
    const keys = [lowestKey, highestKey];
    /** The new value of each curve that gets one: its two ends. */
    const curves = new Map<SettingInfo, number[]>();
    for (const [name, { line, node }] of oldValues) {
        const { curve, end } = replaced.get(name) ?? {};
        if (curve === undefined || end === undefined) {
            continue;
        }
        const section = curve.name.slice(0, curve.name.indexOf('.'));
        if (setInFile.has(curve.name)) {
            report(
                line,
                section,
                `${name} is now part of the curve ${curve.name}, which this file sets; ignored`,
            );
            continue;
        }
        const number = readValue({ ...curve, kind: 'number', integer: false }, node);
        if (typeof number !== 'number') {
            report(line, section, `${name}: expected a number, found ${describe(node)}; ignored`);
            continue;
        }
        if (!inRange(curve, number)) {
            report(line, section, `${outOfRange({ ...curve, name }, number)}; ignored`);
            continue;
        }
        const builtIn = isCurve(curve.defaultValue) ? curve.defaultValue : [];
        const both = curves.get(curve) ?? [
            builtIn.at(0)?.[1] ?? number,
            builtIn.at(-1)?.[1] ?? number,
        ];
        both[end] = number;
        curves.set(curve, both);
        report(
            line,
            section,
            `${name} is now part of the curve ${curve.name}: read as its value at ${ends[end] ?? ''}`,
        );
    }
    for (const [curve, [low = 1, high = 1]] of curves) {
        values.set(curve.name, [
            [keys[0] ?? lowestKey, low],
            [keys[1] ?? highestKey, high],
        ]);
    }
}

/**
 * Reads settings from TOML `text`, merging what it sets over the built-in values in `schema`.
 * `source` names the text in messages (usually the file's path).
 *
 * Never stops for a problem it can work around: an unknown setting or section is ignored, and a
 * value of the wrong kind or out of range keeps the built-in value, each reported with its line.
 * Returns an error with the line and column only when `text` isn't valid TOML at all.
 */
export function parseSettings(
    text: string,
    source: string,
    schema: SettingsSchema,
): Loaded | { error: string } {
    let program: AST.TOMLProgram;
    try {
        program = parseTOML(text, { tomlVersion: '1.0' });
    } catch (error) {
        const { lineNumber, column, message } = error as {
            lineNumber?: number;
            column?: number;
            message?: string;
        };
        return {
            error: `${source}:${String(lineNumber ?? 1)}:${String((column ?? 0) + 1)}: ${message ?? String(error)}`,
        };
    }

    const sections = new Map<string, SectionInfo>(schema.sections.map((s) => [s.name, s]));
    const settings = new Map<string, SettingInfo>(schema.settings.map((s) => [s.name, s]));
    const values = builtInValues(schema);
    const problems: Problem[] = [];
    const report = (line: number, section: string, message: string) => {
        problems.push({ line, section, message: `${source}:${String(line)}: ${message}` });
    };
    /** For each setting a curve replaces (e.g. `hammer.massLow`): the curve, and which end. */
    const replaced = new Map<string, { curve: SettingInfo; end: 0 | 1 }>();
    for (const info of schema.settings) {
        if (info.replaces !== undefined) {
            replaced.set(info.replaces[0], { curve: info, end: 0 });
            replaced.set(info.replaces[1], { curve: info, end: 1 });
        }
    }
    /** What the file gave the settings curves replace, by name, with their lines. */
    const oldValues = new Map<string, { line: number; node: AST.TOMLContentNode }>();
    /** The settings the file sets itself, whether or not they were valid. */
    const setInFile = new Set<string>();
    /** Keys already reported, so each is reported once (e.g. `[piano]` and `[piano.extra]`). */
    const reported = new Set<string>();
    /** Whether `key` is yet to be reported; from now on, it has been. */
    const once = (key: string): boolean => {
        if (reported.has(key)) {
            return false;
        }
        reported.add(key);
        return true;
    };

    for (const entry of entriesOf(program)) {
        const [sectionName = '', key] = entry.path;
        const section = sections.get(sectionName);
        if (!section) {
            if (once(sectionName)) {
                report(entry.line, '', `unknown section or setting '${sectionName}'; ignored`);
            }
            continue;
        }
        if (key === undefined) {
            // The section itself: it must be a table.
            const found = entry.arrayOfTables ? 'a list' : entry.value && describe(entry.value);
            if (found && once(sectionName)) {
                report(
                    entry.line,
                    sectionName,
                    `${sectionName}: expected a section ([${sectionName}]), found ${found}; ignored`,
                );
            }
            continue;
        }
        if (reported.has(sectionName)) {
            continue; // a section that isn't a table was reported already
        }
        const name = `${sectionName}.${key}`;
        const info = settings.get(name);
        const isSetting = entry.path.length === 2 && entry.value !== undefined;
        if (!info) {
            if (!once(name)) {
                continue;
            }
            if (replaced.has(name) && entry.path.length === 2 && entry.value !== undefined) {
                oldValues.set(name, { line: entry.line, node: entry.value });
                continue;
            }
            const retired = section.retired.find((old) => old.name === key);
            if (key === section.notSettable) {
                report(
                    entry.line,
                    sectionName,
                    `${name} can't be set here: ${section.notSettableReason}; ignored`,
                );
            } else if (retired !== undefined) {
                report(
                    entry.line,
                    sectionName,
                    `${name} is no longer used: ${retired.reason}; ignored`,
                );
            } else {
                report(entry.line, sectionName, `unknown setting '${name}'; ignored`);
            }
            continue;
        }
        if (!isSetting) {
            // A known setting given as a table (`[string.gain]` or `string.gain.x = 1`).
            if (once(name)) {
                report(
                    entry.line,
                    sectionName,
                    `${name}: expected ${expectation(info)}, found a section; using the built-in value`,
                );
            }
            continue;
        }
        const node = entry.value as AST.TOMLContentNode;
        // Set here, even if refused below: the settings a curve replaces don't fill in for it.
        setInFile.add(name);
        const value = readValue(info, node);
        if (typeof value === 'object' && !Array.isArray(value)) {
            const found =
                value.entry === undefined
                    ? `found ${describe(value.node)}`
                    : `but entry ${String(value.entry)} is ${describe(value.node)}`;
            report(
                value.node.loc.start.line,
                sectionName,
                `${name}: expected ${expectation(info)}, ${found}; using the built-in value`,
            );
            continue;
        }
        const problem = problemWithValue(info, value);
        if (problem) {
            report(node.loc.start.line, sectionName, problem);
            continue;
        }
        values.set(name, value);
    }

    readReplacedSettings(oldValues, replaced, setInFile, values, report);

    // Stable, so problems on one line keep the order they were found in.
    return { values, text, problems: problems.toSorted((a, b) => a.line - b.line) };
}
