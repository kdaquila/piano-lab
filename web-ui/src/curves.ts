// Curves: settings that vary along the keyboard, as [key, value] points (see docs/web-api.md).
// The value between points follows the same curve the audio service plays: a monotone cubic
// through the logarithms of the values (Fritsch and Carlson, as SciPy's PchipInterpolator), level
// beyond the first and last points. Drawn here; the audio service's is the one heard.

import { highestKey, lowestKey } from '@piano-lab/web-api';

/** A curve's points: [key, value] pairs in order of key, keys as MIDI note numbers. */
export type Points = readonly (readonly [number, number])[];

/** -1, 0 or 1, as `x` is negative, zero or positive. */
function sign(x: number): number {
    return x > 0 ? 1 : x < 0 ? -1 : 0;
}

/**
 * The curve's value at `key` as piano-lab reads it: rounded to a whole number for a count, such as
 * each key's strings (`integer`).
 */
export function shownAt(points: Points, key: number, integer: boolean): number {
    const value = curveAt(points, key);
    return integer ? Math.round(value) : value;
}

/** The curve's value at `key`. `points` must be a valid curve (at least one point, in order). */
export function curveAt(points: Points, key: number): number {
    const first = points[0];
    const last = points.at(-1);
    if (first === undefined || last === undefined) return 1;
    if (key <= first[0]) return first[1];
    if (key >= last[0]) return last[1];
    const n = points.length;
    const keys = points.map((point) => point[0]);
    const logs = points.map((point) => Math.log(point[1]));
    const h = keys.slice(1).map((k, i) => k - (keys[i] ?? 0));
    const slope = logs.slice(1).map((y, i) => (y - (logs[i] ?? 0)) / (h[i] ?? 1));
    const d = Array.from({ length: n }, () => 0);
    const at = (array: readonly number[], i: number) => array[i] ?? 0;
    if (n === 2) {
        d[0] = at(slope, 0);
        d[1] = at(slope, 0);
    } else {
        for (let k = 1; k + 1 < n; k++) {
            const before = at(slope, k - 1);
            const after = at(slope, k);
            if (sign(before) * sign(after) <= 0) {
                d[k] = 0;
            } else {
                const w1 = 2 * at(h, k) + at(h, k - 1);
                const w2 = at(h, k) + 2 * at(h, k - 1);
                d[k] = (w1 + w2) / (w1 / before + w2 / after);
            }
        }
        const end = (h0: number, h1: number, s0: number, s1: number) => {
            let slopeAt = ((2 * h0 + h1) * s0 - h0 * s1) / (h0 + h1);
            if (sign(slopeAt) !== sign(s0)) {
                slopeAt = 0;
            } else if (sign(s0) !== sign(s1) && Math.abs(slopeAt) > Math.abs(3 * s0)) {
                slopeAt = 3 * s0;
            }
            return slopeAt;
        };
        d[0] = end(at(h, 0), at(h, 1), at(slope, 0), at(slope, 1));
        d[n - 1] = end(at(h, n - 2), at(h, n - 3), at(slope, n - 2), at(slope, n - 3));
    }
    let k = 0;
    while (at(keys, k + 1) < key) k++;
    if (at(keys, k + 1) === key) return points[k + 1]?.[1] ?? 1;
    const width = at(h, k);
    const t = (key - at(keys, k)) / width;
    const t2 = t * t;
    const t3 = t2 * t;
    return Math.exp(
        (2 * t3 - 3 * t2 + 1) * at(logs, k) +
            (t3 - 2 * t2 + t) * width * at(d, k) +
            (-2 * t3 + 3 * t2) * at(logs, k + 1) +
            (t3 - t2) * width * at(d, k + 1),
    );
}

const noteNames = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];

/** A key's name, e.g. A0, C4 (middle C) or F♯6. */
export function keyName(key: number): string {
    return `${noteNames[key % 12] ?? ''}${String(Math.floor(key / 12) - 1)}`;
}

/** Whether `key` is a black key. */
export function isBlackKey(key: number): boolean {
    return [1, 3, 6, 8, 10].includes(key % 12);
}

/** `value` kept within `min`-`max`. */
function clamp(value: number, min: number, max: number): number {
    return Math.min(Math.max(value, min), max);
}

/** A value set by dragging or the arrows: 4 significant figures, as the sliders set them. */
export function roundValue(value: number): number {
    return Number(value.toPrecision(4));
}

/**
 * Point `index` moved to `key` and `value`: the key kept between its neighbours' (each key holds
 * one point) and on the keyboard, the value within the setting's `min`-`max`.
 */
export function movePoint(
    points: Points,
    index: number,
    key: number,
    value: number,
    min: number,
    max: number,
): Points {
    const low = (points[index - 1]?.[0] ?? lowestKey - 1) + 1;
    const high = (points[index + 1]?.[0] ?? highestKey + 1) - 1;
    const moved = [clamp(Math.round(key), low, high), clamp(value, min, max)] as const;
    return points.map((point, i) => (i === index ? moved : point));
}

/** The curve with a point added at `key` (if no point is there), and where it went. */
export function addPoint(
    points: Points,
    key: number,
    value: number,
    min: number,
    max: number,
): { points: Points; index: number } | undefined {
    const at = clamp(Math.round(key), lowestKey, highestKey);
    if (points.some(([k]) => k === at)) return undefined;
    const index = points.filter(([k]) => k < at).length;
    const added = [at, clamp(value, min, max)] as const;
    return {
        points: [...points.slice(0, index), added, ...points.slice(index)],
        index,
    };
}

/** The curve without point `index`; a curve keeps at least one point. */
export function removePoint(points: Points, index: number): Points {
    return points.length > 1 ? points.filter((_, i) => i !== index) : points;
}

/**
 * The values a plot of `points` shows, on a log scale: around the curve's own values with room to
 * drag them (a factor of 3 either side, and at least a factor of 10 in all), within the setting's
 * `min`-`max`.
 */
export function plotRange(points: Points, min: number, max: number): [number, number] {
    const values = points.map(([, value]) => value);
    let low = Math.min(...values) / 3;
    let high = Math.max(...values) * 3;
    if (high / low < 10) {
        const middle = Math.sqrt(low * high);
        low = middle / Math.sqrt(10);
        high = middle * Math.sqrt(10);
    }
    return [clamp(low, min, max), clamp(high, min, max)];
}

/** Values for a log scale's grid lines between `low` and `high`: 1, 2 and 5 times powers of 10. */
export function gridValues(low: number, high: number): number[] {
    const values: number[] = [];
    for (let power = Math.floor(Math.log10(low)); power <= Math.ceil(Math.log10(high)); power++) {
        for (const step of [1, 2, 5]) {
            const value = step * 10 ** power;
            if (value >= low && value <= high) values.push(Number(value.toPrecision(3)));
        }
    }
    return values;
}
