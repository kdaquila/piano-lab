// The piano: which one the keys are (a preset from published measurements, or your own design),
// and its strings' design, as curves along the keyboard. A preset sets every one of the design's
// settings at once, its strings' and its soundboard's; changing any of them afterwards makes the
// design your own.

import { FormControl, InputLabel, MenuItem, Select, Stack, Typography } from '@mui/material';
import type { SettingsPreset, SettingValue } from '@piano-lab/web-api';
import type { ReactNode } from 'react';
import { CurveSetting } from './CurveSetting.tsx';
import { usePiano, useSender } from './piano.tsx';
import { SettingSlider } from './SettingSlider.tsx';

/**
 * The presets that set a whole piano's design: those whose settings are all the strings'
 * (`string.*`) and the soundboard's (`soundboard.*`).
 */
export function pianoPresets(presets: readonly SettingsPreset[]): readonly SettingsPreset[] {
    return presets.filter((preset) => {
        const names = Object.keys(preset.values);
        return (
            names.length > 0 &&
            names.every((name) => name.startsWith('string.') || name.startsWith('soundboard.'))
        );
    });
}

/** Whether two setting values are the same: numbers, texts, lists and curves alike. */
export function same(a: SettingValue | undefined, b: SettingValue): boolean {
    return JSON.stringify(a) === JSON.stringify(b);
}

/** The preset `settings` hold every value of, or undefined when they hold none whole. */
export function presetIn(
    settings: Readonly<Record<string, SettingValue>>,
    presets: readonly SettingsPreset[],
): SettingsPreset | undefined {
    return presets.find((preset) =>
        Object.entries(preset.values).every(([name, value]) => same(settings[name], value)),
    );
}

/** The choice of piano: a preset, or the design as it is when it's none of them. */
export function PianoChoice(): ReactNode {
    const presets = pianoPresets(usePiano((state) => state.presets));
    const settings = usePiano((state) => state.settings);
    const sender = useSender();
    if (presets.length === 0) return null;

    const current = presetIn(settings, presets);
    const id = 'piano-choice';
    return (
        <FormControl fullWidth>
            <InputLabel id={id} shrink>
                Piano
            </InputLabel>
            <Select
                labelId={id}
                displayEmpty
                notched
                label="Piano"
                value={current?.name ?? ''}
                onChange={(event) => {
                    const chosen = presets.find((preset) => preset.name === event.target.value);
                    if (chosen !== undefined) sender.setSettings(chosen.values);
                }}
                renderValue={(name) =>
                    presets.find((preset) => preset.name === name)?.title ?? 'Your own design'
                }
            >
                {presets.map((preset) => (
                    <MenuItem
                        key={preset.name}
                        value={preset.name}
                        sx={{ whiteSpace: 'normal', maxWidth: 'min(640px, 100vw)' }}
                    >
                        <Stack>
                            <span>{preset.title}</span>
                            <Typography variant="caption" color="text.secondary">
                                {preset.about}
                            </Typography>
                        </Stack>
                    </MenuItem>
                ))}
                {current === undefined && (
                    <MenuItem value="" disabled>
                        Your own design
                    </MenuItem>
                )}
            </Select>
        </FormControl>
    );
}

/** The strings' design, for the settings panel: each curve along the keyboard. */
export function StringDesign(): ReactNode {
    return (
        <Stack spacing={1}>
            <Typography variant="subtitle1" component="h3">
                Strings
            </Typography>
            <CurveSetting name="string.length" label="Speaking length" />
            <CurveSetting name="string.coreDiameter" label="Core wire" />
            <SettingSlider name="string.woundStrings" label="Wound strings (keys from A0)" />
            <CurveSetting name="string.windingDiameter" label="Copper winding" />
            <CurveSetting name="string.youngsModulus" label="Wire stiffness (Young's modulus)" />
            <CurveSetting name="string.strings" label="Strings per key" />
            <CurveSetting name="string.unisonDetune" label="Unison detune (cents)" />
        </Stack>
    );
}
