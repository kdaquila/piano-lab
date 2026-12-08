// The web UI's one screen (or, on a device that hasn't paired, the pairing screen): a bar with
// the status and the settings button; the controls played
// with (volume, release, and the stretch tuning and string stiffness to compare by ear); the
// keyboard along the bottom, where the hands rest on a touch
// screen; and the log's status line under it. Settings and the log open as panels.

import {
    AppBar,
    Box,
    Chip,
    IconButton,
    LinearProgress,
    Paper,
    Stack,
    Toolbar,
    Typography,
} from '@mui/material';
import { useState, type ReactNode } from 'react';
import { Keyboard } from './keyboard/Keyboard.tsx';
import { LogPanel, LogStatus } from './LogPanel.tsx';
import { PairingScreen } from './pairing/PairingScreen.tsx';
import { usePiano } from './piano.tsx';
import { SettingSlider } from './SettingSlider.tsx';
import { SettingsPanel } from './SettingsPanel.tsx';
import { PianoChoice } from './StringScale.tsx';

/** The stretch for people: 0 is equal temperament, 1 the tuned piano (100%). */
export function formatStretch(stretch: number): string {
    return stretch === 0 ? 'Equal temperament' : `${Math.round(stretch * 100)}%`;
}

/** The strings' stiffness for people: 0 is harmonic, 1 a concert grand's (100%). */
export function formatStiffness(scale: number): string {
    return scale === 0 ? 'Harmonic' : `${Math.round(scale * 100)}%`;
}

/**
 * The volume for people, in decibels: 0 dB is where the loudest key played alone just reaches
 * full scale; above it the output's limiter keeps the loudest strikes inside it.
 */
export function formatVolume(gain: number): string {
    const db = Math.round(20 * Math.log10(gain));
    return db > 0 ? `+${db} dB` : `${db} dB`;
}

interface Props {
    /** A pairing code from the page's address (a QR code's), for the pairing screen. */
    pairCode?: string | undefined;
}

export function App({ pairCode }: Props): ReactNode {
    const unpaired = usePiano((state) => state.client === 'unpaired');
    // A code works once: a device unpaired later starts again with an empty screen.
    const [code, setCode] = useState(pairCode);
    return unpaired ? <PairingScreen code={code} onPaired={() => setCode(undefined)} /> : <Piano />;
}

/** The piano: everything once this page may use piano-lab. */
function Piano(): ReactNode {
    const [settingsOpen, setSettingsOpen] = useState(false);
    const [logOpen, setLogOpen] = useState(false);
    return (
        <Box sx={{ height: '100dvh', display: 'flex', flexDirection: 'column' }}>
            <AppBar position="static" color="default" elevation={0}>
                <Toolbar>
                    <Typography variant="h6" component="h1" sx={{ flex: 1 }}>
                        piano-lab
                    </Typography>
                    <NetworkOn />
                    <Load />
                    <Status />
                    <IconButton
                        aria-label="Open settings"
                        onClick={() => setSettingsOpen(true)}
                        size="large"
                        sx={{ ml: 1 }}
                    >
                        <GearIcon />
                    </IconButton>
                </Toolbar>
            </AppBar>
            <Box component="main" sx={{ flex: 1, overflowY: 'auto', p: 2 }}>
                <Paper variant="outlined" sx={{ p: 2, maxWidth: 720, mx: 'auto' }}>
                    <Stack spacing={1}>
                        <SettingSlider
                            name="string.gain"
                            label="Volume"
                            format={formatVolume}
                            extra={<LevelMeter />}
                        />
                        <SettingSlider name="string.releaseT60" label="Release" />
                        <StretchSlider />
                        <PianoChoice />
                        <SettingSlider
                            name="string.inharmonicity"
                            label="String stiffness"
                            format={formatStiffness}
                        />
                    </Stack>
                </Paper>
            </Box>
            <Box sx={{ px: 2, pb: 1 }}>
                <Keyboard />
            </Box>
            <Box sx={{ borderTop: 1, borderColor: 'divider' }}>
                <LogStatus onOpen={() => setLogOpen(true)} />
            </Box>
            <SettingsPanel open={settingsOpen} onClose={() => setSettingsOpen(false)} />
            <LogPanel open={logOpen} onClose={() => setLogOpen(false)} />
        </Box>
    );
}

/**
 * The stretch tuning, disabled while the strings are harmonic: the tuning follows the strings'
 * stiffness, so harmonic strings are tuned to equal temperament whatever the stretch says.
 */
function StretchSlider(): ReactNode {
    const harmonic = usePiano((state) => state.settings['string.inharmonicity'] === 0);
    return (
        <SettingSlider
            name="tuning.stretch"
            label="Stretch tuning"
            format={formatStretch}
            disabledBecause={harmonic ? 'no effect while the strings are harmonic' : undefined}
        />
    );
}

/** What piano-lab is doing, as a chip: reconnecting, starting, running, ... */
function Status(): ReactNode {
    const connection = usePiano((state) => state.connection);
    const service = usePiano((state) => state.service);
    const [label, color] =
        connection !== 'open'
            ? (['Connecting to piano-lab…', 'warning'] as const)
            : service === 'running'
              ? (['Ready', 'success'] as const)
              : service === 'restarting'
                ? (['Audio restarting…', 'warning'] as const)
                : service === 'stopping'
                  ? (['Stopping', 'default'] as const)
                  : (['Audio starting…', 'info'] as const);
    // An <output>: a status that screen readers announce when it changes.
    return <Chip component="output" label={label} color={color} />;
}

/** A load above this share of the audio blocks' time shows amber: the piano is getting busy. */
const busyLoad = 0.5;
/** A load above this shows red: close to glitching (at 1, blocks are late). */
const overloaded = 0.8;

/**
 * How much of the audio blocks' time the piano took to render, at its busiest over the last
 * second, while the audio service runs. Not an <output>: it changes every second, which a screen
 * reader would announce each time.
 */
function Load(): ReactNode {
    const load = usePiano((state) => state.load);
    if (load === undefined) return null;
    const color = load.peak > overloaded ? 'error' : load.peak > busyLoad ? 'warning' : 'default';
    return (
        <Chip
            label={`Load ${Math.round(load.peak * 100)}%`}
            title={`Audio load: ${Math.round(load.peak * 100)}% at its busiest, ${Math.round(load.average * 100)}% on average, over the last second`}
            color={color}
            variant="outlined"
            sx={{ mr: 1 }}
        />
    );
}

/** A reminder, while network mode is on, that devices on the network may be using piano-lab. */
function NetworkOn(): ReactNode {
    const on = usePiano((state) => state.settings['server.listen'] === 'network');
    return on ? <Chip label="Network on" variant="outlined" sx={{ mr: 1 }} /> : null;
}

/** The output level, as a thin bar beside the volume. */
function LevelMeter(): ReactNode {
    const level = usePiano((state) => state.level);
    return (
        <LinearProgress
            variant="determinate"
            aria-label="Output level"
            value={Math.min(level, 1) * 100}
            color={level > 1 ? 'error' : 'primary'}
            sx={{
                height: 6,
                borderRadius: 3,
                mt: 1,
                '& .MuiLinearProgress-bar': { transition: 'none' },
            }}
        />
    );
}

function GearIcon(): ReactNode {
    return (
        <svg width="24" height="24" viewBox="0 0 24 24" aria-hidden="true" fill="currentColor">
            <path d="M19.14 12.94a7.07 7.07 0 0 0 0-1.88l2.03-1.58a.5.5 0 0 0 .12-.64l-1.92-3.32a.5.5 0 0 0-.6-.22l-2.39.96a7 7 0 0 0-1.63-.94l-.36-2.54A.5.5 0 0 0 13.9 2h-3.8a.5.5 0 0 0-.49.42l-.36 2.54a7 7 0 0 0-1.63.94l-2.39-.96a.5.5 0 0 0-.6.22L2.71 8.48a.5.5 0 0 0 .12.64l2.03 1.58a7.07 7.07 0 0 0 0 1.88l-2.03 1.58a.5.5 0 0 0-.12.64l1.92 3.32a.5.5 0 0 0 .6.22l2.39-.96c.5.39 1.05.7 1.63.94l.36 2.54a.5.5 0 0 0 .49.42h3.8a.5.5 0 0 0 .49-.42l.36-2.54a7 7 0 0 0 1.63-.94l2.39.96a.5.5 0 0 0 .6-.22l1.92-3.32a.5.5 0 0 0-.12-.64zM12 15.5A3.5 3.5 0 1 1 12 8.5a3.5 3.5 0 0 1 0 7z" />
        </svg>
    );
}
