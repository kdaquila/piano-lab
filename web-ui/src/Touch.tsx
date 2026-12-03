// The touch: how hard a key must be played for soft and loud, set to suit the keyboard played. A
// graph shows the curve, velocity across and level up, and marks each note played on it for a few
// seconds, so it's plain which velocities the keyboard sends; three sliders set it.

import { Stack, Typography, useTheme } from '@mui/material';
import { useEffect, useState, type ReactNode } from 'react';
import { usePiano } from './piano.tsx';
import { SettingSlider } from './SettingSlider.tsx';
import type { PlayedNoteSeen } from './store.ts';
import { levelDb, type Touch } from './touch.ts';

/** How long a note played stays marked on the graph, in milliseconds. */
export const markedForMs = 4_000;
/** How often the graph redraws while notes are marked, so they fade, in milliseconds. */
const fadeEveryMs = 200;

/** The graph's size, in its own units. */
const width = 300;
const height = 150;
/** Room for the axes' labels. */
const left = 34;
const bottom = 22;
const top = 8;
const right = 8;

/** The touch's settings, once they've all arrived. */
function useTouch(): Touch | undefined {
    const slowestHammer = usePiano((state) => state.settings['touch.slowestHammer']);
    const fastestHammer = usePiano((state) => state.settings['touch.fastestHammer']);
    const weight = usePiano((state) => state.settings['touch.weight']);
    if (
        typeof slowestHammer !== 'number' ||
        typeof fastestHammer !== 'number' ||
        typeof weight !== 'number'
    ) {
        return undefined;
    }
    return { slowestHammer, fastestHammer, weight };
}

/** The notes played within the last `markedForMs`, redrawn as they fade. */
function useRecentNotes(): { notes: readonly PlayedNoteSeen[]; now: number } {
    const played = usePiano((state) => state.played);
    const [ticked, setTicked] = useState(() => Date.now());
    const newest = played.at(-1)?.at;
    useEffect(() => {
        if (newest === undefined) return undefined;
        const timer = setInterval(() => {
            const time = Date.now();
            setTicked(time);
            if (time - newest > markedForMs) clearInterval(timer);
        }, fadeEveryMs);
        return () => clearInterval(timer);
    }, [newest]);
    // A note just heard is newer than the last tick: it shows at once, fully.
    const now = Math.max(ticked, newest ?? 0);
    return { notes: played.filter((note) => now - note.at <= markedForMs), now };
}

/** The lowest level the graph shows, in dB: at least 40 below the top, more if the curve is. */
export function graphFloorDb(touch: Touch): number {
    const lowest = Math.min(levelDb(touch, 1), levelDb(touch, 127));
    return Math.min(-40, Math.floor(lowest / 10) * 10);
}

/** The graph of the touch, with the notes played marked on it. */
export function TouchGraph({ touch }: { touch: Touch }): ReactNode {
    const theme = useTheme();
    const { notes, now } = useRecentNotes();
    const floor = graphFloorDb(touch);
    const x = (midi: number): number => left + ((midi - 1) / 126) * (width - left - right);
    const y = (db: number): number => top + (db / floor) * (height - top - bottom);
    const curve = Array.from({ length: 127 }, (_, i) => {
        const midi = i + 1;
        return `${i === 0 ? 'M' : 'L'}${x(midi).toFixed(1)},${y(levelDb(touch, midi)).toFixed(1)}`;
    }).join(' ');
    const velocities = notes.map((note) => Math.round(note.velocity * 127));
    const label =
        velocities.length === 0
            ? 'The touch curve. Play some notes to see their velocities on it.'
            : `The touch curve, with recent notes at velocities ${Math.min(...velocities)} to ${Math.max(...velocities)}.`;
    const axis = theme.palette.text.secondary;
    return (
        <Stack spacing={0.5}>
            <svg viewBox={`0 0 ${width} ${height}`} role="img" aria-label={label}>
                <line x1={left} y1={top} x2={left} y2={height - bottom} stroke={axis} />
                <line
                    x1={left}
                    y1={height - bottom}
                    x2={width - right}
                    y2={height - bottom}
                    stroke={axis}
                />
                <text x={left - 4} y={top + 4} fontSize={10} fill={axis} textAnchor="end">
                    0 dB
                </text>
                <text x={left - 4} y={height - bottom} fontSize={10} fill={axis} textAnchor="end">
                    {floor}
                </text>
                {[1, 64, 127].map((midi) => (
                    <text
                        key={midi}
                        x={x(midi)}
                        y={height - bottom + 12}
                        fontSize={10}
                        fill={axis}
                        textAnchor="middle"
                    >
                        {midi}
                    </text>
                ))}
                <text
                    x={(left + width - right) / 2}
                    y={height - 1}
                    fontSize={10}
                    fill={axis}
                    textAnchor="middle"
                >
                    Velocity
                </text>
                <path d={curve} fill="none" stroke={theme.palette.primary.main} strokeWidth={2} />
                {notes.map((note) => {
                    const midi = Math.min(Math.max(Math.round(note.velocity * 127), 1), 127);
                    const age = (now - note.at) / markedForMs;
                    return (
                        <circle
                            key={note.id}
                            data-testid="played-note"
                            cx={x(midi)}
                            cy={y(levelDb(touch, midi))}
                            r={4}
                            fill={theme.palette.secondary.main}
                            opacity={Math.max(0.15, 1 - age)}
                        />
                    );
                })}
            </svg>
            <Typography variant="body2" color="text.secondary">
                {velocities.length === 0
                    ? 'Play your keyboard to see which velocities it sends.'
                    : `Recent notes: velocity ${Math.min(...velocities)} to ${Math.max(...velocities)}.`}
            </Typography>
        </Stack>
    );
}

/** The touch's section of the settings panel: the graph and its three sliders. */
export function TouchSettings(): ReactNode {
    const touch = useTouch();
    if (touch === undefined) return null;
    return (
        <Stack spacing={1}>
            <Typography variant="subtitle1" component="h3">
                Touch
            </Typography>
            <Typography variant="body2" color="text.secondary">
                How hard to play for soft and loud, to suit your keyboard. It stays when you change
                piano.
            </Typography>
            <TouchGraph touch={touch} />
            <SettingSlider name="touch.weight" label="Light or heavy" />
            <SettingSlider name="touch.slowestHammer" label="Softest hammer" />
            <SettingSlider name="touch.fastestHammer" label="Loudest hammer" />
        </Stack>
    );
}
