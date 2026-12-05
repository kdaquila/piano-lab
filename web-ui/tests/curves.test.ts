// The curve math the editor draws with: the same curve the audio service plays, and the edits.

import { describe, expect, it } from 'vitest';
import {
    addPoint,
    curveAt,
    gridValues,
    isBlackKey,
    keyName,
    movePoint,
    plotRange,
    removePoint,
    roundValue,
    shownAt,
} from '../src/curves.ts';

describe('curveAt', () => {
    it('is level for one point, and beyond the first and last', () => {
        expect(curveAt([[60, 2.5]], 21)).toBe(2.5);
        expect(curveAt([[60, 2.5]], 108)).toBe(2.5);
        const curve = [
            [40, 2],
            [80, 4],
        ] as const;
        expect(curveAt(curve, 21)).toBe(2);
        expect(curveAt(curve, 108)).toBe(4);
    });

    it('draws a straight line on a log scale between two points', () => {
        const curve = [
            [21, 11],
            [108, 3.5],
        ] as const;
        for (let key = 21; key <= 108; key++) {
            expect(curveAt(curve, key)).toBeCloseTo(11 * (3.5 / 11) ** ((key - 21) / 87), 12);
        }
    });

    it("matches SciPy's monotone cubic through the logarithms, as the audio service does", () => {
        // The same reference values as the audio service's tests (engine-core/tests/curve_tests.cpp).
        const falling = [
            [21, 11],
            [40, 9],
            [64, 6],
            [90, 5.5],
            [108, 3.5],
        ] as const;
        const expected: [number, number][] = [
            [25, 10.635185558251951],
            [50, 7.497504881892548],
            [80, 5.717736296952347],
            [107, 3.6212069096629382],
        ];
        for (const [key, value] of expected) {
            expect(curveAt(falling, key) / value).toBeCloseTo(1, 12);
        }
        const peaked = [
            [21, 1],
            [50, 8],
            [70, 2],
            [108, 4],
        ] as const;
        expect(curveAt(peaked, 45) / 7.583796502342246).toBeCloseTo(1, 12);
        expect(curveAt(peaked, 65) / 2.4837156241469676).toBeCloseTo(1, 12);
    });

    it('passes through each point exactly', () => {
        const curve = [
            [21, 1],
            [30, 50],
            [31, 2],
            [108, 0.5],
        ] as const;
        for (const [key, value] of curve) {
            expect(curveAt(curve, key)).toBe(value);
        }
    });
});

describe('keys', () => {
    it('are named as on a piano', () => {
        expect(keyName(21)).toBe('A0');
        expect(keyName(60)).toBe('C4');
        expect(keyName(90)).toBe('F♯6');
        expect(keyName(108)).toBe('C8');
        expect(isBlackKey(61)).toBe(true);
        expect(isBlackKey(60)).toBe(false);
    });
});

describe('editing', () => {
    const curve = [
        [21, 10],
        [60, 5],
        [108, 2],
    ] as const;

    it('moves a point, keeping it between its neighbours and in range', () => {
        expect(movePoint(curve, 1, 70.4, 6, 1, 50)).toEqual([
            [21, 10],
            [70, 6],
            [108, 2],
        ]);
        expect(movePoint(curve, 1, 10, 100, 1, 50)[1]).toEqual([22, 50]);
        expect(movePoint(curve, 1, 200, 0.1, 1, 50)[1]).toEqual([107, 1]);
        expect(movePoint(curve, 0, 0, 10, 1, 50)[0]).toEqual([21, 10]);
    });

    it('rounds dragged values to 4 significant figures, as the sliders do, and keeps others', () => {
        expect(roundValue(16.68196244799057)).toBe(16.68);
        expect(movePoint(curve, 1, 60, 16.68196244799057, 1, 50)[1]).toEqual([
            60, 16.68196244799057,
        ]);
    });

    it('adds a point in order of key, unless one is there', () => {
        expect(addPoint(curve, 40, 7, 1, 50)).toEqual({
            points: [
                [21, 10],
                [40, 7],
                [60, 5],
                [108, 2],
            ],
            index: 1,
        });
        expect(addPoint(curve, 60, 7, 1, 50)).toBeUndefined();
    });

    it('removes a point, but never the last one', () => {
        expect(removePoint(curve, 1)).toEqual([
            [21, 10],
            [108, 2],
        ]);
        expect(removePoint([[60, 3]], 0)).toEqual([[60, 3]]);
    });
});

describe('the plot', () => {
    it('shows the curve with room to drag, within the setting’s range', () => {
        // At least a factor of 10, around a lone value.
        const [lone, loneHigh] = plotRange([[60, 10]], 1, 50);
        expect(lone).toBeCloseTo(10 / Math.sqrt(10));
        expect(loneHigh).toBeCloseTo(10 * Math.sqrt(10));
        expect(plotRange([[60, 40]], 1, 50)[1]).toBe(50);
        const [low, high] = plotRange(
            [
                [21, 1000],
                [108, 100000],
            ],
            100,
            1e7,
        );
        expect(low).toBeCloseTo(1000 / 3);
        expect(high).toBeCloseTo(300000);
    });

    it('draws grid lines at 1, 2 and 5', () => {
        expect(gridValues(0.3, 30)).toEqual([0.5, 1, 2, 5, 10, 20]);
    });
});

describe('shownAt', () => {
    it('rounds a count to the whole number piano-lab reads, and leaves other values be', () => {
        const curve = [
            [21, 3],
            [108, 1],
        ] as const;
        expect(shownAt(curve, 21, true)).toBe(3);
        expect(shownAt(curve, 64, true)).toBe(2);
        expect(shownAt(curve, 64, false)).toBeCloseTo(curveAt(curve, 64));
        expect(shownAt(curve, 64, false)).not.toBe(2);
    });
});
