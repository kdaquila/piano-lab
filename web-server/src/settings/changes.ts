// Changing settings by name, as clients ask to: every change is checked against the schema, and
// either all of them apply or none do.

import type { CurveValue, SettingInfo, SettingValue } from '@piano-lab/web-api';
import { curveProblem, isCurve } from './curves.ts';
import { inRange, isAChoice, notAChoice, numberText, outOfRange } from './reading.ts';
import type { SettingsSchema } from './schema.ts';

/** What kind of value `value` is, as people would say it. */
function kindOf(value: SettingValue): string {
    if (typeof value === 'number') {
        return 'a number';
    }
    if (typeof value === 'string') {
        return 'text';
    }
    return isCurve(value) ? 'a curve' : 'a list';
}

/** What's wrong with setting `info` to `value`, or nothing. */
function problemWith(info: SettingInfo, value: SettingValue): string | undefined {
    if (info.startupOnly) {
        return `${info.name} is read when piano-lab starts: change it in settings.toml while piano-lab is stopped`;
    }
    switch (info.kind) {
        case 'number': {
            if (typeof value !== 'number') {
                return `${info.name}: expected ${info.integer ? 'a whole number, 0 or more' : 'a number'}, found ${kindOf(value)}`;
            }
            if (info.integer && !(Number.isInteger(value) && value >= 0)) {
                return `${info.name}: expected a whole number, 0 or more, found ${numberText(info, value)}`;
            }
            return inRange(info, value) ? undefined : outOfRange(info, value);
        }
        case 'text':
            if (typeof value !== 'string') {
                return `${info.name}: expected text, found ${kindOf(value)}`;
            }
            return isAChoice(info, value) ? undefined : notAChoice(info, value);
        case 'textList':
            return Array.isArray(value) && !isCurve(value)
                ? undefined
                : `${info.name}: expected a list of names, found ${kindOf(value)}`;
        case 'curve': {
            // An empty list is a curve with no points.
            if (!Array.isArray(value) || (value.length > 0 && !isCurve(value))) {
                return `${info.name}: expected a curve, a list of [key, value] points, found ${kindOf(value)}`;
            }
            const problem = curveProblem(info, value as CurveValue);
            return problem === undefined ? undefined : `${info.name}: ${problem}`;
        }
    }
}

/**
 * `current` with `changes` applied, or every problem with them: an unknown name ("unknown setting
 * 'string.gian'"), a value of the wrong kind ("string.gain: expected a number, found text") or out of
 * range ("string.gain: 20 is outside 0.001-10"), a text that isn't one of the setting's choices, or a
 * setting read only at start-up (`startupOnly`). Problems come in the schema's order, then unknown names
 * in alphabetical order. Unlike the file, which falls back to the built-in value, a bad change is
 * refused, so nothing changes unless all of `changes` are valid.
 */
export function withChanges(
    current: ReadonlyMap<string, SettingValue>,
    changes: Readonly<Record<string, SettingValue>>,
    schema: SettingsSchema,
): { values: Map<string, SettingValue> } | { errors: string[] } {
    const values = new Map(current);
    const errors: string[] = [];
    const known = new Set<string>();
    for (const info of schema.settings) {
        known.add(info.name);
        if (!Object.hasOwn(changes, info.name)) {
            continue;
        }
        const value = changes[info.name] as SettingValue;
        const problem = problemWith(info, value);
        if (problem) {
            errors.push(problem);
        } else {
            values.set(info.name, value);
        }
    }
    const unknown = Object.keys(changes)
        .filter((name) => !known.has(name))
        .toSorted();
    errors.push(...unknown.map((name) => `unknown setting '${name}'`));
    return errors.length > 0 ? { errors } : { values };
}
