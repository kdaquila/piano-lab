// The soundboard (step 6.2): a drawing of it from above, as piano-lab lays it out from the
// settings, beside its settings. The drawing shows the board's outline and ribs, every key's
// strings from where they start to where they meet their bridge, and the two bridges through
// those points; it follows every change, the strings' lengths included. Under it, what's solved of
// the board's modes (step 6.3).

import { Alert, Box, Stack, Typography } from '@mui/material';
import type { BoardPoint, Soundboard } from '@piano-lab/web-api';
import type { ReactNode } from 'react';
import { keyName } from './curves.ts';
import { usePiano } from './piano.tsx';
import { SettingSlider } from './SettingSlider.tsx';

/** The lowest key's MIDI note, A0. */
const lowestKey = 21;

/** Room around the drawing, in metres. */
const margin = 0.05;

/** The box the drawing needs, in board metres: the board and every string. */
function extent(board: Soundboard): {
    left: number;
    right: number;
    bottom: number;
    top: number;
} {
    const points: BoardPoint[] = [
        ...board.outline,
        ...board.keys.flatMap((key) => [key.start, key.bridge]),
    ];
    const xs = points.map((p) => p.x);
    const ys = points.map((p) => p.y);
    return {
        left: Math.min(...xs) - margin,
        right: Math.max(...xs) + margin,
        bottom: Math.min(...ys) - margin,
        top: Math.max(...ys) + margin,
    };
}

/** An SVG path through `points`, in the drawing's frame (y up the page is +y on the board). */
function path(points: readonly BoardPoint[], close = false): string {
    const steps = points.map((p, i) => `${i === 0 ? 'M' : 'L'}${String(p.x)} ${String(-p.y)}`);
    return steps.join(' ') + (close ? ' Z' : '');
}

/** The names of the keys whose strings end off the board, lowest first. */
export function keysOffBoard(board: Soundboard): string[] {
    return board.keys.flatMap((key, i) => (key.onBoard ? [] : [keyName(lowestKey + i)]));
}

/** The drawing: the board from above, the strings starting at the bottom (on a grand, the keyboard). */
export function SoundboardDrawing({ board }: { board: Soundboard }): ReactNode {
    const box = extent(board);
    const width = box.right - box.left;
    const height = box.top - box.bottom;
    const bass = board.keys.filter((key) => key.bassBridge).map((key) => key.bridge);
    const treble = board.keys.filter((key) => !key.bassBridge).map((key) => key.bridge);
    const named = board.keys.map((key, i) => ({
        key,
        name: keyName(lowestKey + i),
    }));
    // Thin lines are a fixed share of the drawing, whatever the board's size.
    const thin = Math.max(width, height) / 400;
    return (
        <Box
            component="svg"
            aria-label="The soundboard from above, the strings starting at the bottom"
            viewBox={`${String(box.left)} ${String(-box.top)} ${String(width)} ${String(height)}`}
            sx={{ width: '100%', maxHeight: 420, display: 'block' }}
        >
            <path
                d={path(board.outline, true)}
                fill="#e9cf9f"
                stroke="#8a6a3a"
                strokeWidth={thin * 2}
            />
            {board.ribs.map((rib) => (
                <line
                    key={`${String(rib.from.x)},${String(rib.from.y)}`}
                    x1={rib.from.x}
                    y1={-rib.from.y}
                    x2={rib.to.x}
                    y2={-rib.to.y}
                    stroke="#c9a66b"
                    strokeWidth={board.ribWidth}
                />
            ))}
            {named.map(({ key, name }) => (
                <line
                    key={name}
                    x1={key.start.x}
                    y1={-key.start.y}
                    x2={key.bridge.x}
                    y2={-key.bridge.y}
                    stroke={key.bassBridge ? '#9c6b30' : '#7a7a7a'}
                    strokeWidth={thin * (key.bassBridge ? 1.5 : 0.8)}
                    opacity={0.7}
                />
            ))}
            {(
                [
                    ['bass', bass],
                    ['treble', treble],
                ] as const
            ).map(
                ([name, bridge]) =>
                    bridge.length > 1 && (
                        <path
                            key={name}
                            d={path(bridge)}
                            fill="none"
                            stroke="#5b3a1a"
                            strokeWidth={thin * 5}
                            strokeLinecap="round"
                            strokeLinejoin="round"
                        />
                    ),
            )}
            {named.map(({ key, name }) => (
                <circle
                    key={name}
                    cx={key.bridge.x}
                    cy={-key.bridge.y}
                    r={thin * (key.onBoard ? 1.6 : 4)}
                    fill={key.onBoard ? '#2b1a0a' : '#d32f2f'}
                >
                    <title>{name}</title>
                </circle>
            ))}
        </Box>
    );
}

/** What's wrong with the board as laid out, if anything. */
function SoundboardProblems({ board }: { board: Soundboard }): ReactNode {
    const off = keysOffBoard(board);
    return (
        <>
            {board.outlineCrosses && (
                <Alert severity="warning">The board&apos;s outline crosses itself.</Alert>
            )}
            {off.length > 0 && (
                <Alert severity="warning">
                    {off.length === 1 ? 'One key' : `${String(off.length)} keys`}
                    &apos; strings end off the board: {off.join(', ')}.
                </Alert>
            )}
        </>
    );
}

/** What piano-lab has solved of the board's modes (step 6.3). */
export function SoundboardModesLine(): ReactNode {
    const modes = usePiano((state) => state.soundboardModes);
    if (modes === undefined) return null;
    if (modes.state === 'solving') {
        return <Typography variant="body2">Solving the board&apos;s modes…</Typography>;
    }
    if (modes.state === 'unsolvable') {
        return (
            <Typography variant="body2">
                The board&apos;s modes can&apos;t be solved while its outline crosses itself or
                leaves no board inside.
            </Typography>
        );
    }
    const kHz = (hertz: number) => `${(hertz / 1000).toFixed(2)} kHz`;
    // Closer ribs than a real board's raise the cutoff past what piano-lab solves.
    const where =
        modes.upTo < modes.cutoff
            ? `, as high as piano-lab solves (the ribs start to trap waves between them at ${kHz(modes.cutoff)})`
            : ', where the ribs start to trap waves between them';
    const more = modes.count > modes.lowest.length ? ', …' : '';
    const lowest =
        modes.lowest.length === 0
            ? ''
            : `; the lowest at ${modes.lowest.map((f) => f.toFixed(0)).join(', ')}${more} Hz`;
    return (
        <Typography variant="body2">
            {`${modes.count} modes below ${kHz(modes.upTo)}${where}${lowest}. Solved in ${modes.seconds.toFixed(1)} s.`}
        </Typography>
    );
}

/** The soundboard, for the settings panel: its drawing, then its settings. */
export function SoundboardDesign(): ReactNode {
    const board = usePiano((state) => state.soundboard);
    return (
        <Stack spacing={1}>
            <Typography variant="subtitle1" component="h3">
                Soundboard
            </Typography>
            {board !== undefined && (
                <>
                    <SoundboardDrawing board={board} />
                    <SoundboardProblems board={board} />
                </>
            )}
            <SoundboardModesLine />
            <Typography variant="subtitle2" component="h4">
                Outline
            </Typography>
            <SettingSlider name="soundboard.width" label="Width (front edge)" />
            <SettingSlider name="soundboard.length" label="Length (spine)" />
            <SettingSlider name="soundboard.cheekLength" label="Cheek" />
            <SettingSlider name="soundboard.tailWidth" label="Tail" />
            <SettingSlider name="soundboard.tailCurve" label="Tail curve" />
            <SettingSlider name="soundboard.bendX" label="Bent side heads to (across)" />
            <SettingSlider name="soundboard.bendY" label="Bent side heads to (along)" />
            <Typography variant="subtitle2" component="h4">
                Ribs
            </Typography>
            <SettingSlider name="soundboard.ribs" label="Ribs" />
            <SettingSlider name="soundboard.ribSpacing" label="Rib spacing" />
            <SettingSlider name="soundboard.ribAngle" label="Rib angle" />
            <SettingSlider name="soundboard.ribWidth" label="Rib width" />
            <SettingSlider name="soundboard.ribHeight" label="Rib height" />
            <SettingSlider name="soundboard.ribEndHeight" label="Rib height at its ends" />
            <SettingSlider name="soundboard.ribTaper" label="Rib scallop length" />
            <Typography variant="subtitle2" component="h4">
                The board and its spruce
            </Typography>
            <SettingSlider name="soundboard.thickness" label="Thickness (middle)" />
            <SettingSlider name="soundboard.edgeThickness" label="Thickness (rim)" />
            <SettingSlider name="soundboard.spruceDensity" label="Spruce density" />
            <SettingSlider name="soundboard.spruceAlongGrain" label="Stiffness along the grain" />
            <SettingSlider name="soundboard.spruceAcrossGrain" label="Stiffness across the grain" />
            <SettingSlider name="soundboard.spruceShear" label="Shear stiffness" />
            <SettingSlider name="soundboard.sprucePoisson" label="Poisson ratio" />
            <SettingSlider name="soundboard.lossFactor" label="Loss factor" />
            <Typography variant="subtitle2" component="h4">
                Rim
            </Typography>
            <SettingSlider name="soundboard.rimDepth" label="Rim depth (below the board)" />
            <SettingSlider name="soundboard.rimThickness" label="Rim thickness" />
            <SettingSlider name="soundboard.plateMass" label="Iron plate mass" />
            <SettingSlider name="soundboard.rimLoss" label="Rim loss factor" />
            <Typography variant="subtitle2" component="h4">
                Bridges
            </Typography>
            <SettingSlider name="soundboard.bridgeHeight" label="Treble bridge height" />
            <SettingSlider name="soundboard.bassBridgeHeight" label="Bass bridge height" />
            <SettingSlider name="soundboard.bridgeWidth" label="Bridge width" />
            <Typography variant="subtitle2" component="h4">
                How the strings lie
            </Typography>
            <SettingSlider name="soundboard.stringStart" label="Strings start (at the spine)" />
            <SettingSlider name="soundboard.stringStartAngle" label="Strings start: slope" />
            <SettingSlider name="soundboard.bassBridgeKeys" label="Keys on the bass bridge" />
            <SettingSlider name="soundboard.bassFirst" label="Bass: lowest key starts at" />
            <SettingSlider name="soundboard.bassLast" label="Bass: highest key starts at" />
            <SettingSlider name="soundboard.bassAngleFirst" label="Bass: lowest key's angle" />
            <SettingSlider name="soundboard.bassAngleLast" label="Bass: highest key's angle" />
            <SettingSlider name="soundboard.trebleFirst" label="Treble: lowest key starts at" />
            <SettingSlider name="soundboard.trebleLast" label="Treble: highest key starts at" />
            <SettingSlider name="soundboard.trebleAngleFirst" label="Treble: lowest key's angle" />
            <SettingSlider name="soundboard.trebleAngleLast" label="Treble: highest key's angle" />
        </Stack>
    );
}
