// Resetting the piano: every setting back to built-in but those that hook piano-lab up, once asked.

import { act, fireEvent, render, screen } from '@testing-library/react';
import { describe, expect, it } from 'vitest';
import type { SettingInfo, SettingValue } from '@piano-lab/web-api';
import { PianoProvider } from '../src/piano.tsx';
import { pianoResets, ResetPiano } from '../src/ResetPiano.tsx';
import { createPianoStore } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

function info(name: string, defaultValue: SettingInfo['defaultValue'], more = {}): SettingInfo {
    return {
        name,
        kind: typeof defaultValue === 'number' ? 'number' : 'curve',
        unit: '',
        description: '',
        defaultValue,
        integer: false,
        restartsDevices: false,
        startupOnly: false,
        ...more,
    };
}

const schema: SettingInfo[] = [
    info('string.gain', 0.5),
    info('tuning.a4Hz', 440),
    info('hammer.mass', [
        [21, 10],
        [108, 5],
    ]),
    info('audio.sampleRate', 48000, { restartsDevices: true }),
    info('server.listen', 'local', { kind: 'text' }),
    info('server.port', 8080, { startupOnly: true }),
];

const changed: Record<string, SettingValue> = {
    'string.gain': 0.2,
    'tuning.a4Hz': 440,
    'hammer.mass': [[21, 12]],
    'audio.sampleRate': 96000,
    'server.listen': 'network',
    'server.port': 9000,
};

describe('resetting the piano', () => {
    it('puts back every piano setting that differs, but not the hookups', () => {
        const byName = Object.fromEntries(schema.map((i) => [i.name, i]));
        expect(pianoResets(byName, changed)).toEqual({
            'string.gain': 0.5,
            'hammer.mass': [
                [21, 10],
                [108, 5],
            ],
        });
    });

    function setUp(settings: Record<string, SettingInfo['defaultValue']>) {
        const store = createPianoStore();
        const sender = standInSender();
        render(
            <PianoProvider store={store} sender={sender} api={standInApi()}>
                <ResetPiano />
            </PianoProvider>,
        );
        act(() => {
            store.getState().setSchema(schema);
            store.getState().setSettings(settings);
        });
        return sender;
    }

    it('asks first, and sends the resets only once confirmed', () => {
        const sender = setUp(changed);
        fireEvent.click(screen.getByRole('button', { name: 'Reset the piano…' }));
        expect(screen.getByText(/The 2 settings you've changed/)).toBeTruthy();
        expect(sender.setSettings).not.toHaveBeenCalled();
        fireEvent.click(screen.getByRole('button', { name: 'Reset' }));
        expect(sender.setSettings).toHaveBeenCalledExactlyOnceWith({
            'string.gain': 0.5,
            'hammer.mass': [
                [21, 10],
                [108, 5],
            ],
        });
    });

    it('sends nothing when cancelled', () => {
        const sender = setUp(changed);
        fireEvent.click(screen.getByRole('button', { name: 'Reset the piano…' }));
        fireEvent.click(screen.getByRole('button', { name: 'Cancel' }));
        expect(sender.setSettings).not.toHaveBeenCalled();
    });

    it("resets nothing piano-lab hasn't sent a value for", () => {
        const byName = Object.fromEntries(schema.map((i) => [i.name, i]));
        expect(pianoResets(byName, {})).toEqual({});
        expect(pianoResets(byName, { 'tuning.a4Hz': 432 })).toEqual({ 'tuning.a4Hz': 440 });
    });

    it('says when the piano is already built-in', () => {
        setUp({
            ...changed,
            'string.gain': 0.5,
            'hammer.mass': [
                [21, 10],
                [108, 5],
            ],
        });
        const button = screen.getByRole('button', {
            name: 'Already built-in',
        }) as HTMLButtonElement;
        expect(button.disabled).toBe(true);
    });
});
