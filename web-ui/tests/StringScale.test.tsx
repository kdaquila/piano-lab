// The choice of piano: which preset the settings hold, and choosing one sets all its settings.

import { act, fireEvent, render, screen, within } from '@testing-library/react';
import { describe, expect, it } from 'vitest';
import type { SettingsPreset } from '@piano-lab/web-api';
import { PianoProvider } from '../src/piano.tsx';
import { SettingSlider } from '../src/SettingSlider.tsx';
import { PianoChoice, pianoPresets, presetIn } from '../src/StringScale.tsx';
import { createPianoStore } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

const grand: SettingsPreset = {
    name: 'concertGrand',
    title: 'Concert grand (Steinway D)',
    about: 'A report',
    values: {
        'string.length': [
            [21, 2009],
            [108, 49],
        ],
        'string.woundStrings': 20,
        'soundboard.ribs': 17,
    },
};
const upright: SettingsPreset = {
    name: 'upright',
    title: 'Upright (Nyström)',
    about: 'A paper',
    values: { 'string.length': [[21, 1165]], 'string.woundStrings': 32 },
};
const notStrings: SettingsPreset = {
    name: 'quiet',
    title: 'Quiet',
    about: '',
    values: { 'string.gain': 0.1, 'hammer.mass': [[21, 5]] },
};

describe('the piano presets', () => {
    it('are those that set only the strings and the soundboard', () => {
        expect(pianoPresets([grand, notStrings, upright])).toEqual([grand, upright]);
    });

    it('are found in the settings when every value matches, curves included', () => {
        const settings = { ...grand.values, 'string.gain': 0.5 };
        expect(presetIn(settings, [grand, upright])).toBe(grand);
        expect(presetIn({ ...settings, 'string.woundStrings': 21 }, [grand, upright])).toBe(
            undefined,
        );
        expect(
            presetIn({ ...settings, 'string.length': [[21, 2009]] }, [grand, upright]),
        ).toBeUndefined();
    });
});

describe('the choice of piano', () => {
    function setUp() {
        const store = createPianoStore();
        const sender = standInSender();
        render(
            <PianoProvider store={store} sender={sender} api={standInApi()}>
                <PianoChoice />
            </PianoProvider>,
        );
        act(() => {
            store.getState().setPresets([grand, upright, notStrings]);
            store.getState().setSettings({ ...grand.values });
        });
        return { store, sender };
    }

    it('shows the pianos piano-lab has, and sets every value of the one chosen', () => {
        const { sender } = setUp();
        const choice = screen.getByRole('combobox', { name: 'Piano' });
        expect(choice.textContent).toBe('Concert grand (Steinway D)');
        fireEvent.mouseDown(choice);
        const options = within(screen.getByRole('listbox')).getAllByRole('option');
        expect(options.map((option) => option.textContent)).toEqual([
            'Concert grand (Steinway D)A report',
            'Upright (Nyström)A paper',
        ]);
        fireEvent.click(options[1] as HTMLElement);
        expect(sender.setSettings).toHaveBeenLastCalledWith(upright.values);
    });

    it('says the design is your own once it is none of them', () => {
        const { store } = setUp();
        act(() => store.getState().setSettings({ ...grand.values, 'string.woundStrings': 18 }));
        expect(screen.getByRole('combobox', { name: 'Piano' }).textContent).toBe('Your own design');
    });
});

describe('a count on a slider', () => {
    it('moves one whole number a key press, even over a short range', () => {
        const store = createPianoStore();
        const sender = standInSender();
        render(
            <PianoProvider store={store} sender={sender} api={standInApi()}>
                <SettingSlider name="string.woundStrings" label="Wound strings" />
            </PianoProvider>,
        );
        act(() => {
            store.getState().setSchema([
                {
                    name: 'string.woundStrings',
                    kind: 'number',
                    min: 0,
                    max: 88,
                    unit: 'keys',
                    description: '',
                    defaultValue: 20,
                    integer: true,
                    restartsDevices: false,
                    startupOnly: false,
                },
            ]);
            store.getState().setSettings({ 'string.woundStrings': 32 });
        });
        const slider = screen.getByRole('slider', { name: 'Wound strings' });
        fireEvent.keyDown(slider, { key: 'ArrowLeft' });
        expect(sender.setSettings).toHaveBeenLastCalledWith({ 'string.woundStrings': 31 });
        fireEvent.keyDown(slider, { key: 'PageUp' });
        expect(sender.setSettings).toHaveBeenLastCalledWith({ 'string.woundStrings': 41 });
    });
});
