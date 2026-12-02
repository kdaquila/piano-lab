// How setting values are written: as TOML in the settings file, and as text in messages.

import type { SettingValue } from '@piano-lab/web-api';

/** Significant digits in a number in a message, as C's `%g` gives. */
const messageDigits = 6;

/**
 * `value` for a message, as C's `%g` writes it (the audio service's messages do the same): six
 * significant digits, trailing zeros dropped, and an exponent only for very small or large
 * numbers. E.g. 0.005, 1e-05, 48000, 1e+20.
 */
export function formatNumber(value: number): string {
    if (Number.isNaN(value)) {
        return 'nan';
    }
    if (!Number.isFinite(value)) {
        return value > 0 ? 'inf' : '-inf';
    }
    if (value === 0) {
        return Object.is(value, -0) ? '-0' : '0';
    }
    const [mantissa = '', exponentText = '0'] = value.toExponential(messageDigits - 1).split('e');
    const exponent = Number(exponentText);
    if (exponent < -4 || exponent >= messageDigits) {
        const digits = String(Math.abs(exponent)).padStart(2, '0');
        return `${dropTrailingZeros(mantissa)}e${exponent < 0 ? '-' : '+'}${digits}`;
    }
    return dropTrailingZeros(value.toFixed(messageDigits - 1 - exponent));
}

/** `text` (a number with a point) without trailing zeros, nor a trailing point. */
function dropTrailingZeros(text: string): string {
    return text.includes('.') ? text.replace(/\.?0+$/, '') : text;
}

/**
 * A number as TOML, in full: the shortest text that reads back as exactly `value`. A whole
 * number gets a `.0` once it's past what a double holds exactly, so it's read back as a float:
 * as an integer, it could be past the 64 bits TOML allows (5.6e20 is 555555555555555600000).
 */
export function tomlNumber(value: number): string {
    if (Number.isNaN(value)) {
        return 'nan';
    }
    if (!Number.isFinite(value)) {
        return value > 0 ? 'inf' : '-inf';
    }
    const text = String(value);
    return /^-?\d+$/.test(text) && !Number.isSafeInteger(value) ? `${text}.0` : text;
}

/** `text` as a TOML string in double quotes, with quotes, backslashes and control characters escaped. */
export function tomlString(text: string): string {
    let result = '"';
    for (const c of text) {
        const code = c.codePointAt(0) ?? 0;
        if (c === '"' || c === '\\') {
            result += `\\${c}`;
        } else if (code < 0x20 || code === 0x7f) {
            result += `\\u${code.toString(16).toUpperCase().padStart(4, '0')}`;
        } else {
            result += c;
        }
    }
    return `${result}"`;
}

/** A setting's value as TOML: a curve as [key, value] pairs, e.g. `[[21, 11], [108, 3.5]]`. */
export function tomlValue(value: SettingValue): string {
    if (typeof value === 'number') {
        return tomlNumber(value);
    }
    if (typeof value === 'string') {
        return tomlString(value);
    }
    return `[${value
        .map((item) =>
            typeof item === 'string' ? tomlString(item) : `[${item.map(tomlNumber).join(', ')}]`,
        )
        .join(', ')}]`;
}

/** Whether two values are the same setting value: a list (or a curve) item by item. */
export function sameValue(a: SettingValue, b: SettingValue): boolean {
    if (Array.isArray(a) && Array.isArray(b)) {
        return (
            a.length === b.length &&
            a.every((item, index) => {
                const other = b[index];
                return Array.isArray(item) && Array.isArray(other)
                    ? item.length === other.length && item.every((n, i) => Object.is(n, other[i]))
                    : item === other;
            })
        );
    }
    return Object.is(a, b);
}
