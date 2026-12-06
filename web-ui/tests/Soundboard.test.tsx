// The soundboard panel: its drawing follows the layout piano-lab sends, and it says when a key's
// strings end off the board or the outline crosses itself, and what's solved of its modes.

import { act, render, screen } from '@testing-library/react';
import { describe, expect, it } from 'vitest';
import type { BoardKey, Soundboard } from '@piano-lab/web-api';
import { PianoProvider } from '../src/piano.tsx';
import { keysOffBoard, SoundboardDesign } from '../src/Soundboard.tsx';
import { createPianoStore } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

/** A key whose strings run from (x, -0.2) up to (x, 0.5), on the board unless `off`. */
function key(x: number, off = false): BoardKey {
    return {
        start: { x, y: -0.2 },
        bridge: { x, y: off ? 1.5 : 0.5 },
        bassBridge: x < 0.3,
        onBoard: !off,
    };
}

/** A metre-square board with one rib and 88 keys, the last `off` of them off it. */
function board(off = 0): Soundboard {
    return {
        outline: [
            { x: 0, y: 0 },
            { x: 1, y: 0 },
            { x: 1, y: 1 },
            { x: 0, y: 1 },
        ],
        outlineCrosses: false,
        ribs: [{ from: { x: 0, y: 0.2 }, to: { x: 1, y: 0.8 } }],
        ribWidth: 0.025,
        keys: Array.from({ length: 88 }, (_, i) => key((i + 0.5) / 88, i >= 88 - off)),
    };
}

describe('the soundboard panel', () => {
    function setUp(soundboard: Soundboard | undefined) {
        const store = createPianoStore();
        render(
            <PianoProvider store={store} sender={standInSender()} api={standInApi()}>
                <SoundboardDesign />
            </PianoProvider>,
        );
        if (soundboard !== undefined) act(() => store.getState().setSoundboard(soundboard));
        return store;
    }

    it('draws nothing until piano-lab has laid the board out', () => {
        setUp(undefined);
        expect(screen.queryByRole('img')).toBeNull();
    });

    it('draws the board, its rib, every key and both bridges', () => {
        setUp(board());
        const drawing = screen.getByLabelText(/soundboard from above/);
        expect(drawing.querySelectorAll('line')).toHaveLength(1 + 88);
        expect(drawing.querySelectorAll('circle')).toHaveLength(88);
        // The outline and the two bridges.
        expect(drawing.querySelectorAll('path')).toHaveLength(3);
        expect(screen.queryByRole('alert')).toBeNull();
    });

    it('names the keys whose strings end off the board', () => {
        setUp(board(2));
        expect(screen.getByRole('alert').textContent).toContain('2 keys');
        expect(screen.getByRole('alert').textContent).toContain('B7, C8');
    });

    it('says when the outline crosses itself', () => {
        setUp({ ...board(), outlineCrosses: true });
        expect(screen.getByRole('alert').textContent).toContain('crosses itself');
    });

    it("says while the board's modes are solved, then what was found", () => {
        const store = setUp(board());
        act(() =>
            store.getState().setSoundboardModes({
                state: 'solving',
                cutoff: 0,
                upTo: 0,
                count: 0,
                lowest: [],
                seconds: 0,
            }),
        );
        expect(screen.getByText(/Solving the board/)).toBeDefined();
        act(() =>
            store.getState().setSoundboardModes({
                state: 'solved',
                cutoff: 1503.4,
                upTo: 1503.4,
                count: 77,
                lowest: [82.4, 108.3, 146.9],
                seconds: 2.97,
            }),
        );
        const line = screen.getByText(/77 modes below 1.50 kHz/).textContent;
        expect(line).toContain('where the ribs start to trap waves');
        expect(line).toContain('82, 108, 147, … Hz');
        expect(line).toContain('Solved in 3.0 s');
    });

    it('says when ribs closer than a real board are solved only so high', () => {
        const store = setUp(board());
        act(() =>
            store.getState().setSoundboardModes({
                state: 'solved',
                cutoff: 5400,
                upTo: 2000,
                count: 0,
                lowest: [],
                seconds: 5,
            }),
        );
        const line = screen.getByText(/0 modes below 2.00 kHz/).textContent;
        expect(line).toContain('as high as piano-lab solves');
        expect(line).toContain('at 5.40 kHz');
        expect(line).not.toContain('the lowest');
    });

    it("says when the board's modes can't be solved", () => {
        const store = setUp(board());
        act(() =>
            store.getState().setSoundboardModes({
                state: 'unsolvable',
                cutoff: 0,
                upTo: 0,
                count: 0,
                lowest: [],
                seconds: 0.1,
            }),
        );
        expect(screen.getByText(/can.t be solved/)).toBeDefined();
    });
});

describe('the keys off the board', () => {
    it('are named lowest first', () => {
        const laidOut = board();
        laidOut.keys[0] = key(0, true);
        laidOut.keys[39] = key(0.5, true);
        expect(keysOffBoard(laidOut)).toEqual(['A0', 'C4']);
    });
});
