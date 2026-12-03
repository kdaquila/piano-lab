// The touch: its curve as the sound engine works it out, the notes played marked on it for a few
// seconds, and its sliders.

import { act, render, screen } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { PianoProvider } from '../src/piano.tsx';
import { createPianoStore, maxPlayedNotes } from '../src/store.ts';
import { graphFloorDb, markedForMs, TouchSettings } from '../src/Touch.tsx';
import { hammerSpeed, levelDb, type Touch } from '../src/touch.ts';
import { standInApi, standInSender } from './stand-ins.ts';

const builtIn: Touch = { slowestHammer: 0.25, fastestHammer: 6, weight: 0 };

describe('the touch curve', () => {
    it('throws the slowest hammer at velocity 1 and the fastest at 127, whatever the weight', () => {
        for (const weight of [-1, 0, 0.5, 1]) {
            const touch = { ...builtIn, weight };
            expect(hammerSpeed(touch, 1)).toBeCloseTo(0.25, 12);
            expect(hammerSpeed(touch, 127)).toBeCloseTo(6, 12);
        }
        expect(hammerSpeed(builtIn, 0)).toBeCloseTo(0.25, 12);
        expect(hammerSpeed(builtIn, 200)).toBeCloseTo(6, 12);
    });

    it('is even in decibels when the weight is 0', () => {
        const step = levelDb(builtIn, 2) - levelDb(builtIn, 1);
        for (let midi = 1; midi < 127; midi += 1) {
            expect(levelDb(builtIn, midi + 1) - levelDb(builtIn, midi)).toBeCloseTo(step, 9);
        }
        expect(levelDb(builtIn, 127)).toBeCloseTo(0, 12);
        expect(levelDb(builtIn, 1)).toBeCloseTo(20 * Math.log10(0.25 / 6), 9);
    });

    it('needs more force for loud notes when heavier, and less when lighter', () => {
        expect(hammerSpeed({ ...builtIn, weight: 1 }, 64)).toBeLessThan(hammerSpeed(builtIn, 64));
        expect(hammerSpeed({ ...builtIn, weight: -1 }, 64)).toBeGreaterThan(
            hammerSpeed(builtIn, 64),
        );
    });

    it('is drawn down to at least 40 dB, further when it reaches lower', () => {
        expect(graphFloorDb(builtIn)).toBe(-40);
        expect(graphFloorDb({ ...builtIn, slowestHammer: 0.01 })).toBe(-60);
    });
});

describe('the notes played', () => {
    it('are kept with when they were heard, the most recent only', () => {
        const store = createPianoStore();
        store.getState().addPlayed([{ key: 60, velocity: 0.5 }], 1_000);
        expect(store.getState().played).toEqual([{ id: 1, key: 60, velocity: 0.5, at: 1_000 }]);
        const many = Array.from({ length: maxPlayedNotes + 5 }, (_, i) => ({
            key: 21 + i,
            velocity: 1,
        }));
        store.getState().addPlayed(many, 2_000);
        expect(store.getState().played).toHaveLength(maxPlayedNotes);
        expect(store.getState().played.at(-1)?.key).toBe(21 + maxPlayedNotes + 4);
    });
});

describe('the touch settings', () => {
    beforeEach(() => {
        vi.useFakeTimers();
    });
    afterEach(() => {
        vi.useRealTimers();
    });

    function setUp() {
        const store = createPianoStore();
        store.getState().setSettings({
            'touch.slowestHammer': 0.25,
            'touch.fastestHammer': 6,
            'touch.weight': 0,
        });
        render(
            <PianoProvider store={store} sender={standInSender()} api={standInApi()}>
                <TouchSettings />
            </PianoProvider>,
        );
        return store;
    }

    it('mark each note played on the curve for a few seconds', () => {
        const store = setUp();
        expect(
            screen.getByText('Play your keyboard to see which velocities it sends.'),
        ).toBeTruthy();
        act(() => {
            store.getState().addPlayed([
                { key: 60, velocity: 40 / 127 },
                { key: 64, velocity: 100 / 127 },
            ]);
        });
        expect(screen.getAllByTestId('played-note')).toHaveLength(2);
        expect(screen.getByText('Recent notes: velocity 40 to 100.')).toBeTruthy();
        act(() => {
            vi.advanceTimersByTime(markedForMs + 500);
        });
        expect(screen.queryAllByTestId('played-note')).toHaveLength(0);
    });

    it('show nothing until the touch settings have arrived', () => {
        const store = createPianoStore();
        const { container } = render(
            <PianoProvider store={store} sender={standInSender()} api={standInApi()}>
                <TouchSettings />
            </PianoProvider>,
        );
        expect(container.textContent).toBe('');
    });
});
