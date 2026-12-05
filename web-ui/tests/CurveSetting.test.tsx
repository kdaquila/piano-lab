// The curve editor: a curve setting's summary opens an editor whose points move by finger, by
// keyboard and by typing, each change sent as the whole curve.

import { act, fireEvent, render, screen } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import type { SettingInfo } from '@piano-lab/web-api';
import { CurveSetting, holdToRemoveMs, plotGeometry } from '../src/CurveSetting.tsx';
import { PianoProvider } from '../src/piano.tsx';
import { confirmWithinMs } from '../src/SettingSlider.tsx';
import { createPianoStore } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

const mass: SettingInfo = {
    name: 'hammer.mass',
    kind: 'curve',
    min: 1,
    max: 50,
    unit: 'g',
    description: 'Mass of each hammer',
    defaultValue: [
        [21, 11],
        [108, 3.5],
    ],
    integer: false,
    restartsDevices: false,
    startupOnly: false,
    replaces: ['hammer.massLow', 'hammer.massHigh'],
};

function setUp(
    points: [number, number][] = [
        [21, 11],
        [108, 3.5],
    ],
) {
    const store = createPianoStore();
    const sender = standInSender();
    act(() => {
        store.getState().setSchema([mass]);
        store.getState().setSettings({ 'hammer.mass': points });
    });
    render(
        <PianoProvider store={store} sender={sender} api={standInApi()}>
            <CurveSetting name="hammer.mass" label="Hammer mass" />
        </PianoProvider>,
    );
    fireEvent.click(screen.getByRole('button', { name: /^Edit Hammer mass/ }));
    return { store, sender };
}

/** The curves sent, in order. */
function sent(sender: ReturnType<typeof standInSender>): unknown[] {
    return vi.mocked(sender.setSettings).mock.calls.map(([values]) => values['hammer.mass']);
}

const point = (number: number) =>
    screen.getByRole('button', {
        name: new RegExp(`^Point ${String(number)}:`),
    });

/** Where key `key` is on the plot, in its units (the plot is drawn 1:1 in these tests). */
const xOfKey = (key: number) => plotGeometry.left + (key - 21 + 0.5) * plotGeometry.keyWidth;

beforeEach(() => {
    // jsdom lays nothing out: the plot is drawn at its own size, at the page's corner.
    vi.spyOn(Element.prototype, 'getBoundingClientRect').mockReturnValue({
        left: 0,
        top: 0,
        x: 0,
        y: 0,
        width: plotGeometry.width,
        height: plotGeometry.height,
        right: plotGeometry.width,
        bottom: plotGeometry.height,
        toJSON: () => ({}),
    });
});

afterEach(() => {
    vi.restoreAllMocks();
    vi.useRealTimers();
});

describe('a curve setting', () => {
    it('sums up its curve, and opens an editor with each point named', () => {
        setUp();
        expect(screen.getByRole('dialog', { name: 'Hammer mass' })).toBeTruthy();
        expect(point(1).getAttribute('aria-label')).toBe('Point 1: A0, 11 g');
        expect(point(2).getAttribute('aria-label')).toBe('Point 2: C8, 3.5 g');
    });

    it('moves the chosen point with the arrows, and removes it with Delete', () => {
        const { sender } = setUp([
            [21, 11],
            [60, 7],
            [108, 3.5],
        ]);
        fireEvent.keyDown(point(2), { key: 'ArrowLeft' });
        fireEvent.keyDown(point(2), { key: 'ArrowUp' });
        fireEvent.keyDown(point(2), { key: 'Delete' });
        expect(sent(sender)).toEqual([
            [
                [21, 11],
                [59, 7],
                [108, 3.5],
            ],
            [
                [21, 11],
                [59, 7.14],
                [108, 3.5],
            ],
            [
                [21, 11],
                [108, 3.5],
            ],
        ]);
    });

    it('sets the chosen point from its fields, and refuses a value out of range', () => {
        const { sender } = setUp();
        fireEvent.focus(point(2));
        const value = screen.getByRole('textbox', { name: 'Value (g)' });
        fireEvent.change(value, { target: { value: '80' } });
        expect(screen.getByText('From 1 g to 50 g')).toBeTruthy();
        fireEvent.keyDown(value, { key: 'Enter' });
        expect(sent(sender)).toEqual([]);
        fireEvent.change(value, { target: { value: '4.25' } });
        fireEvent.change(screen.getByRole('textbox', { name: 'Key' }), {
            target: { value: '100' },
        });
        fireEvent.keyDown(value, { key: 'Enter' });
        expect(sent(sender)).toEqual([
            [
                [21, 11],
                [100, 4.25],
            ],
        ]);
    });

    it('adds a point where the plot is tapped', () => {
        const { sender } = setUp();
        const middle = plotGeometry.top + plotGeometry.plotHeight / 2;
        fireEvent.pointerDown(screen.getByTestId('curve-plot'), {
            pointerId: 1,
            clientX: xOfKey(60),
            clientY: middle,
        });
        const [curve] = sent(sender) as [number, number][][];
        expect(curve?.map(([key]) => key)).toEqual([21, 60, 108]);
    });

    it('chooses the point already on a tapped key, adding none', () => {
        const { sender } = setUp([
            [21, 11],
            [60, 7],
            [108, 3.5],
        ]);
        fireEvent.pointerDown(screen.getByTestId('curve-plot'), {
            pointerId: 1,
            clientX: xOfKey(60),
            clientY: plotGeometry.top + 10,
        });
        expect(sent(sender)).toEqual([]);
        expect(screen.getByRole('textbox', { name: 'Key' })).toHaveProperty('value', '60');
    });

    it('drags a point by finger, and sends where it ends up', () => {
        const { sender } = setUp();
        const finger = { pointerId: 1, pointerType: 'touch' };
        fireEvent.pointerDown(point(1), {
            ...finger,
            clientX: xOfKey(21),
            clientY: 100,
        });
        fireEvent.pointerMove(point(1), {
            ...finger,
            clientX: xOfKey(30),
            clientY: 100,
        });
        fireEvent.pointerUp(point(1), {
            ...finger,
            clientX: xOfKey(30),
            clientY: 100,
        });
        const curves = sent(sender) as [number, number][][];
        expect(curves.length).toBeGreaterThan(0);
        expect(curves.at(-1)?.[0]?.[0]).toBe(30);
        expect(curves.at(-1)?.[1]).toEqual([108, 3.5]);
    });

    it('removes a point held still, but never the last one', () => {
        vi.useFakeTimers();
        const { sender } = setUp();
        const finger = {
            pointerId: 1,
            pointerType: 'touch',
            clientX: xOfKey(21),
            clientY: 100,
        };
        fireEvent.pointerDown(point(1), finger);
        act(() => vi.advanceTimersByTime(holdToRemoveMs));
        fireEvent.pointerUp(point(1), finger);
        expect(sent(sender)).toEqual([[[108, 3.5]]]);
        expect(screen.getByRole('button', { name: 'Remove point' })).toHaveProperty(
            'disabled',
            true,
        );
    });

    it('keeps a point a mouse holds still: only fingers and pens remove by holding', () => {
        vi.useFakeTimers();
        const { sender } = setUp();
        const mouse = { pointerId: 1, pointerType: 'mouse', clientX: xOfKey(21), clientY: 100 };
        fireEvent.pointerDown(point(1), mouse);
        act(() => vi.advanceTimersByTime(holdToRemoveMs * 2));
        fireEvent.pointerUp(point(1), mouse);
        expect(sent(sender)).toEqual([]);
    });

    it('changes nothing when a field is left as it was, and keeps a typed value exact', () => {
        const { sender } = setUp([
            [21, 16.68196244799057],
            [108, 3.5],
        ]);
        const value = screen.getByRole('textbox', { name: 'Value (g)' });
        fireEvent.focus(value);
        fireEvent.blur(value);
        fireEvent.keyDown(value, { key: 'Enter' });
        expect(sent(sender)).toEqual([]);
        fireEvent.change(value, { target: { value: '12.3456789' } });
        fireEvent.blur(value);
        expect(sent(sender)).toEqual([
            [
                [21, 12.3456789],
                [108, 3.5],
            ],
        ]);
    });

    it('goes back to the built-in curve, and to piano-lab’s if piano-lab refused a change', () => {
        vi.useFakeTimers();
        const { sender } = setUp([[60, 20]]);
        fireEvent.click(screen.getByRole('button', { name: 'Reset to built-in' }));
        expect(sent(sender)).toEqual([
            [
                [21, 11],
                [108, 3.5],
            ],
        ]);
        expect(point(2)).toBeTruthy();
        // piano-lab didn't take it: the editor shows piano-lab's curve again.
        act(() => vi.advanceTimersByTime(confirmWithinMs));
        expect(screen.queryByRole('button', { name: /^Point 2:/ })).toBeNull();
    });
});

describe('a curve of whole numbers', () => {
    const strings: SettingInfo = {
        name: 'string.strings',
        kind: 'curve',
        min: 1,
        max: 3,
        unit: 'strings',
        description: 'How many strings each key has',
        defaultValue: [
            [21, 1],
            [29, 2],
            [34, 3],
        ],
        integer: true,
        restartsDevices: false,
        startupOnly: false,
    };

    function setUpStrings() {
        const store = createPianoStore();
        const sender = standInSender();
        act(() => {
            store.getState().setSchema([strings]);
            store.getState().setSettings({
                'string.strings': [
                    [21, 1],
                    [29, 2],
                    [34, 3],
                ],
            });
        });
        render(
            <PianoProvider store={store} sender={sender} api={standInApi()}>
                <CurveSetting name="string.strings" label="Strings per key" />
            </PianoProvider>,
        );
        fireEvent.click(screen.getByRole('button', { name: /^Edit Strings per key/ }));
        const curves = () =>
            vi.mocked(sender.setSettings).mock.calls.map(([values]) => values['string.strings']);
        return { curves };
    }

    it('steps a point by whole numbers with the arrows', () => {
        const { curves } = setUpStrings();
        fireEvent.keyDown(point(2), { key: 'ArrowUp' });
        fireEvent.keyDown(point(3), { key: 'ArrowDown' });
        expect(curves()).toEqual([
            [
                [21, 1],
                [29, 3],
                [34, 3],
            ],
            [
                [21, 1],
                [29, 3],
                [34, 2],
            ],
        ]);
    });

    it('refuses a typed value between whole numbers', () => {
        const { curves } = setUpStrings();
        fireEvent.focus(point(2));
        const value = screen.getByRole('textbox', { name: 'Value (strings)' });
        fireEvent.change(value, { target: { value: '2.5' } });
        expect(screen.getByText('A whole number from 1 strings to 3 strings')).toBeTruthy();
        fireEvent.keyDown(value, { key: 'Enter' });
        expect(curves()).toEqual([]);
    });
});
