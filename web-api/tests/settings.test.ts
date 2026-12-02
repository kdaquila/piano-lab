// The settings schemas: the shape checks the web server makes before the audio service sees a
// change.

import { describe, expect, it } from 'vitest';
import { Compile } from 'typebox/compile';
import { SettingValues, maxSettingNameLength, maxSettings } from '../src/index.ts';

const values = Compile(SettingValues);

describe('SettingValues', () => {
    it('accepts settings by name', () => {
        expect(values.Check({})).toBe(true);
        expect(
            values.Check({
                'string.gain': 0.5,
                'audio.type': 'ASIO',
                'midi.inputs': ['A', 'B'],
            }),
        ).toBe(true);
    });

    it('accepts curves as [key, value] points on the keyboard', () => {
        expect(values.Check({ 'hammer.mass': [[21, 11]] })).toBe(true);
        expect(
            values.Check({
                'hammer.mass': [
                    [21, 11],
                    [60, 8],
                    [108, 3.5],
                ],
            }),
        ).toBe(true);
        expect(
            values.Check({
                'hammer.mass': Array.from({ length: 32 }, () => [21, 1]),
            }),
        ).toBe(true);
    });

    it('refuses names that aren’t dotted words, or are too long', () => {
        for (const name of [
            '',
            'bad name',
            'string.',
            '.gain',
            '1st.gain',
            '__proto__.x',
            'string..gain',
        ]) {
            expect(values.Check({ [name]: 1 }), name).toBe(false);
        }
        expect(values.Check({ ['a'.repeat(maxSettingNameLength)]: 1 })).toBe(true);
        expect(values.Check({ ['a'.repeat(maxSettingNameLength + 1)]: 1 })).toBe(false);
    });

    it('refuses values that aren’t plain or are too big', () => {
        for (const value of [
            true,
            null,
            { nested: 1 },
            [1, 2],
            [[21, 1, 2]],
            [[21]],
            [[20, 1]],
            [[109, 1]],
            [[21.5, 1]],
            [['21', 1]],
            Array.from({ length: 33 }, () => [21, 1]),
            'x'.repeat(257),
            Array(65).fill('x'),
        ]) {
            expect(values.Check({ 'string.gain': value }), JSON.stringify(value).slice(0, 40)).toBe(
                false,
            );
        }
        const many = Object.fromEntries(
            Array.from({ length: maxSettings + 1 }, (_, i) => [`s.n${i}`, 1]),
        );
        expect(values.Check(many)).toBe(false);
    });
});
