// Resetting the piano: every setting back to its built-in value at once, but those that hook
// piano-lab up (the audio output, the MIDI inputs and the network), so a reset never silences it
// or drops a paired device. Asks first, as it can't be undone.

import {
    Button,
    Dialog,
    DialogActions,
    DialogContent,
    DialogContentText,
    DialogTitle,
    Stack,
    Typography,
} from '@mui/material';
import type { SettingInfo, SettingValue, SettingValues } from '@piano-lab/web-api';
import { useState, type ReactNode } from 'react';
import { usePiano, useSender } from './piano.tsx';
import { same } from './StringScale.tsx';

/**
 * True when setting `info` hooks piano-lab up rather than shaping the piano: one that reopens the
 * audio or MIDI devices, one read only at startup, or the network's (`server.*`).
 */
export function hooksUp(info: SettingInfo): boolean {
    return info.restartsDevices || info.startupOnly || info.name.startsWith('server.');
}

/**
 * The changes that put every piano setting in `settings` back to its built-in value: only those
 * piano-lab has a value for, so nothing is reset before its settings arrive.
 */
export function pianoResets(
    schema: Readonly<Record<string, SettingInfo>>,
    settings: Readonly<Record<string, SettingValue>>,
): SettingValues {
    return Object.fromEntries(
        Object.values(schema)
            .filter(
                (info) =>
                    !hooksUp(info) &&
                    info.name in settings &&
                    !same(settings[info.name], info.defaultValue),
            )
            .map((info) => [info.name, info.defaultValue]),
    );
}

/** The button that resets the piano, once asked, and says when it's already built-in. */
export function ResetPiano(): ReactNode {
    const schema = usePiano((state) => state.schema);
    const settings = usePiano((state) => state.settings);
    const sender = useSender();
    const [asking, setAsking] = useState(false);
    const resets = pianoResets(schema, settings);
    const changed = Object.keys(resets).length;

    return (
        <Stack spacing={1} sx={{ alignItems: 'flex-start' }}>
            <Typography variant="subtitle1" component="h3">
                Reset the piano
            </Typography>
            <Typography variant="body2" color="text.secondary">
                The tuning, the voicing, the strings, the soundboard, the volume and the touch, back
                to piano-lab&apos;s built-in values. The audio output, the MIDI inputs and the
                network stay as they are.
            </Typography>
            <Button
                variant="outlined"
                color="warning"
                disabled={changed === 0}
                onClick={() => setAsking(true)}
            >
                {changed === 0 ? 'Already built-in' : 'Reset the piano…'}
            </Button>
            <Dialog open={asking && changed > 0} onClose={() => setAsking(false)}>
                <DialogTitle>Reset the piano?</DialogTitle>
                <DialogContent>
                    <DialogContentText>
                        {changed === 1 ? 'The one setting' : `The ${String(changed)} settings`}{' '}
                        you&apos;ve changed (the tuning, the voicing, the strings, the soundboard,
                        the volume and the touch) go back to piano-lab&apos;s built-in values. Your
                        audio output, MIDI inputs and network stay as they are. This can&apos;t be
                        undone.
                    </DialogContentText>
                </DialogContent>
                <DialogActions>
                    <Button onClick={() => setAsking(false)}>Cancel</Button>
                    <Button
                        color="warning"
                        variant="contained"
                        onClick={() => {
                            sender.setSettings(resets);
                            setAsking(false);
                        }}
                    >
                        Reset
                    </Button>
                </DialogActions>
            </Dialog>
        </Stack>
    );
}
