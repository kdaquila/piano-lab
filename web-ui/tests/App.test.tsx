// The whole screen against a stand-in link: the status, the controls drawn from the settings'
// descriptions, and the log's status line.

import { act, fireEvent, render, screen } from '@testing-library/react';
import { describe, expect, it, vi } from 'vitest';
import type { SettingInfo } from '@piano-lab/web-api';
import { App, formatVolume } from '../src/App.tsx';
import { PianoProvider } from '../src/piano.tsx';
import { confirmWithinMs, formatValue } from '../src/SettingSlider.tsx';
import { createPianoStore } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

const number = (name: string, min: number, max: number, unit = ''): SettingInfo => ({
    name,
    kind: 'number',
    min,
    max,
    unit,
    description: name,
    defaultValue: min,
    integer: false,
    restartsDevices: false,
    startupOnly: false,
});

function setUp() {
    const store = createPianoStore();
    const sender = standInSender();
    render(
        <PianoProvider store={store} sender={sender} api={standInApi()}>
            <App />
        </PianoProvider>,
    );
    return { store, sender };
}

/** The store as piano-lab fills it once connected. */
function connect(store: ReturnType<typeof createPianoStore>): void {
    act(() => {
        const state = store.getState();
        state.setConnection('open');
        state.setService('running');
        state.setSchema([
            number('string.gain', 0, 1),
            number('string.releaseT60', 0.01, 30, 's'),
            number('tuning.stretch', 0, 2),
            number('string.inharmonicity', 0, 4),
        ]);
        state.setSettings({
            'string.gain': 0.25,
            'string.releaseT60': 0.25,
            'tuning.stretch': 1,
            'string.inharmonicity': 1,
        });
    });
}

describe('the web UI', () => {
    it('says it’s connecting until piano-lab answers, then that it’s ready', () => {
        const { store } = setUp();
        expect(screen.getByRole('status').textContent).toBe('Connecting to piano-lab…');
        connect(store);
        expect(screen.getByRole('status').textContent).toBe('Ready');
        act(() => store.getState().setService('restarting'));
        expect(screen.getByRole('status').textContent).toBe('Audio restarting…');
    });

    it('shows the audio load while audio runs, amber when busy and red near its limit', () => {
        const { store } = setUp();
        connect(store);
        expect(screen.queryByText(/^Load/)).toBeNull(); // not until piano-lab says
        act(() => store.getState().setLoad({ peak: 0.041, average: 0.02 }));
        const chip = () => screen.getByText(/^Load/).closest('.MuiChip-root');
        expect(screen.getByText('Load 4%')).toBeTruthy();
        expect(chip()?.className).not.toMatch(/colorWarning|colorError/);
        act(() => store.getState().setLoad({ peak: 0.6, average: 0.3 }));
        expect(chip()?.className).toMatch(/colorWarning/);
        act(() => store.getState().setLoad({ peak: 0.9, average: 0.5 }));
        expect(chip()?.className).toMatch(/colorError/);
        act(() => store.getState().setService('restarting'));
        expect(screen.queryByText(/^Load/)).toBeNull();
    });

    it('draws volume and release from the settings, and changes them live', () => {
        const { store, sender } = setUp();
        connect(store);
        const volume = screen.getByRole('slider', { name: 'Volume' });
        expect(volume.getAttribute('aria-valuetext')).toBe('-12 dB');
        const release = screen.getByRole('slider', { name: 'Release' });
        expect(release.getAttribute('aria-valuetext')).toBe('0.25 s');

        fireEvent.keyDown(volume, { key: 'PageUp' });
        expect(sender.setSettings).toHaveBeenLastCalledWith({ 'string.gain': 0.3 });
    });

    it('compares stretch tuning and string stiffness by ear, live', () => {
        const { store, sender } = setUp();
        connect(store);
        const stretch = screen.getByRole('slider', { name: 'Stretch tuning' });
        expect(stretch.getAttribute('aria-valuetext')).toBe('100%');
        const stiffness = screen.getByRole('slider', { name: 'String stiffness' });
        expect(stiffness.getAttribute('aria-valuetext')).toBe('100%');

        fireEvent.keyDown(stretch, { key: 'Home' });
        expect(sender.setSettings).toHaveBeenLastCalledWith({ 'tuning.stretch': 0 });
        fireEvent.keyDown(stiffness, { key: 'Home' });
        expect(sender.setSettings).toHaveBeenLastCalledWith({ 'string.inharmonicity': 0 });
        act(() =>
            store.getState().setSettings({
                'string.gain': 0.25,
                'string.releaseT60': 0.25,
                'tuning.stretch': 0,
                'string.inharmonicity': 0,
            }),
        );
        expect(stretch.getAttribute('aria-valuetext')).toBe('Equal temperament');
        expect(stiffness.getAttribute('aria-valuetext')).toBe('Harmonic');
    });

    it('disables stretch tuning while the strings are harmonic, as it has no effect then', () => {
        const { store } = setUp();
        connect(store);
        const stretch = screen.getByRole('slider', { name: 'Stretch tuning' });
        expect((stretch as HTMLInputElement).disabled).toBe(false);
        expect(screen.queryByText(/no effect while the strings are harmonic/)).toBeNull();

        act(() =>
            store.getState().setSettings({
                'string.gain': 0.25,
                'string.releaseT60': 0.25,
                'tuning.stretch': 1,
                'string.inharmonicity': 0,
            }),
        );
        expect((stretch as HTMLInputElement).disabled).toBe(true);
        // Said where a screen reader reads it too, not only beside the label.
        expect(
            screen.getByRole('slider', {
                description: /no effect while the strings are harmonic/,
            }),
        ).toBe(stretch);
        // It keeps its value for when the strings are stiff again.
        expect(stretch.getAttribute('aria-valuetext')).toBe('100%');

        act(() =>
            store.getState().setSettings({
                'string.gain': 0.25,
                'string.releaseT60': 0.25,
                'tuning.stretch': 1,
                'string.inharmonicity': 0.5,
            }),
        );
        expect((stretch as HTMLInputElement).disabled).toBe(false);
    });

    it('keeps a released slider’s value while piano-lab confirms it, and goes back if it doesn’t', () => {
        vi.useFakeTimers();
        try {
            const { store } = setUp();
            connect(store);
            const volume = screen.getByRole('slider', { name: 'Volume' });
            fireEvent.keyDown(volume, { key: 'PageUp' });
            // Not confirmed yet: the slider keeps the new value rather than snapping back.
            expect(volume.getAttribute('aria-valuetext')).toBe('-10 dB');
            act(() =>
                store.getState().setSettings({ 'string.gain': 0.3, 'string.releaseT60': 0.25 }),
            );
            expect(volume.getAttribute('aria-valuetext')).toBe('-10 dB');

            // A change piano-lab never confirms gives way to the value it has.
            fireEvent.keyDown(volume, { key: 'PageUp' });
            expect(volume.getAttribute('aria-valuetext')).toBe('-9 dB');
            act(() => vi.advanceTimersByTime(confirmWithinMs));
            expect(volume.getAttribute('aria-valuetext')).toBe('-10 dB');
        } finally {
            vi.useRealTimers();
        }
    });

    it('shows a problem on the status line, and the full log in its panel', () => {
        const { store } = setUp();
        expect(screen.getByText('No problems reported')).toBeTruthy();
        act(() => {
            store.getState().addLog('info', 'the piano is ready');
            store.getState().addLog('warning', 'piano-lab sent a message that isn’t JSON');
        });
        expect(screen.getByText('piano-lab sent a message that isn’t JSON')).toBeTruthy();

        fireEvent.click(screen.getByRole('button', { name: 'Open the log' }));
        expect(screen.getByRole('log').textContent).toContain('the piano is ready');
        // The panel has shown the one-off problem, so the status line lets it go.
        expect(screen.getByText('No problems reported')).toBeTruthy();
    });

    it('takes a lasting problem off the status line once it ends', () => {
        const { store } = setUp();
        const noMidi = { level: 'warning' as const, message: 'no MIDI inputs found' };
        act(() => {
            store.getState().addPianoLabLog({ ...noMidi, at: 1, problem: true });
            store.getState().setProblems([noMidi]);
        });
        expect(screen.getByText('no MIDI inputs found')).toBeTruthy();
        act(() => store.getState().setProblems([]));
        expect(screen.getByText('No problems reported')).toBeTruthy();
    });

    it('formats values for people', () => {
        expect(formatValue(0.012345, 's')).toBe('0.0123 s');
        expect(formatValue(440, 'Hz')).toBe('440 Hz');
        expect(formatValue(0.25, '')).toBe('0.25');
    });
});

describe('formatVolume', () => {
    it('shows the volume in decibels from where the loudest key just reaches full scale', () => {
        expect(formatVolume(1)).toBe('0 dB');
        expect(formatVolume(10)).toBe('+20 dB');
        expect(formatVolume(0.1)).toBe('-20 dB');
        expect(formatVolume(0.001)).toBe('-60 dB');
    });
});
