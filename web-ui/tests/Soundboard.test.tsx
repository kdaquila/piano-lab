// The soundboard panel: its drawing follows the layout piano-lab sends, and it says when a key's
// strings end off the board or the outline crosses itself.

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
});

describe('the keys off the board', () => {
    it('are named lowest first', () => {
        const laidOut = board();
        laidOut.keys[0] = key(0, true);
        laidOut.keys[39] = key(0.5, true);
        expect(keysOffBoard(laidOut)).toEqual(['A0', 'C4']);
    });
});
