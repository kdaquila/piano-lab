// Curves: settings that vary along the keyboard, as [key, value] points (see docs/web-api.md).
// Checked here as the audio service checks them (`engine_core::curveProblem`), so a curve that
// reaches it is one it accepts.

import {
    highestKey,
    lowestKey,
    maxCurvePoints,
    type CurveValue,
    type SettingInfo,
    type SettingValue,
} from '@piano-lab/web-api';
import { formatNumber } from './format.ts';

/** Whether `value` is a curve's points: a list whose entries are lists (a list of names isn't). */
export function isCurve(value: SettingValue): value is CurveValue {
    return Array.isArray(value) && value.length > 0 && Array.isArray(value[0]);
}

/** A curve for people, e.g. `[[21, 11], [108, 3.5]]`. */
export function curveText(points: CurveValue): string {
    return `[${points.map(([key, value]) => `[${String(key)}, ${formatNumber(value)}]`).join(', ')}]`;
}

/**
 * What's wrong with `points` as the curve `info`, for people, without the setting's name; or
 * nothing. `points` has the curve's shape (a list of [key, value] pairs); this checks the rest:
 * at least one point and no more than `maxCurvePoints`, whole keys on the keyboard in order, and
 * values in the setting's range, whole numbers where the setting is `integer`.
 */
export function curveProblem(
    info: SettingInfo,
    points: readonly (readonly number[])[],
): string | undefined {
    if (points.length === 0) {
        return 'a curve needs at least one point';
    }
    if (points.length > maxCurvePoints) {
        return `more than ${String(maxCurvePoints)} points`;
    }
    const unit = info.unit ? ` ${info.unit}` : '';
    const min = info.min ?? 0;
    const max = info.max ?? Infinity;
    for (const [index, point] of points.entries()) {
        const number = String(index + 1);
        if (point.length !== 2) {
            return `point ${number} isn't a [key, value] pair`;
        }
        const [key = NaN, value = NaN] = point;
        if (!Number.isInteger(key)) {
            return `point ${number} is at key ${formatNumber(key)}, not a whole key`;
        }
        if (key < lowestKey || key > highestKey) {
            return `point ${number} is at key ${String(key)}, off the keyboard (${String(lowestKey)}-${String(highestKey)})`;
        }
        const before = points[index - 1]?.[0];
        if (before !== undefined && key <= before) {
            return `point ${number} is at key ${String(key)}, not after point ${String(index)}'s key ${String(before)}`;
        }
        if (!(value >= min && value <= max)) {
            return `point ${number}'s value ${formatNumber(value)}${unit} is outside ${formatNumber(min)}-${formatNumber(max)}${unit}`;
        }
        if (info.integer && !Number.isInteger(value)) {
            return `point ${number}'s value ${formatNumber(value)}${unit} isn't a whole number`;
        }
    }
    return undefined;
}
