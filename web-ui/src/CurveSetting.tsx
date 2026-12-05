// A setting that varies along the keyboard (a curve), shown as a small drawing that opens an
// editor: the curve over a keyboard, with points to drag. Made for fingers first: drag a point to
// move it, tap the plot to add one, hold a point to remove it. The chosen point also has number
// fields, and the points take the keyboard (arrows move, Delete removes), for precision and for
// screen readers.
//
// Changes are sent while dragging, at most every 50 ms, as the sliders do.

import {
    Box,
    Button,
    ButtonBase,
    Dialog,
    DialogActions,
    DialogContent,
    DialogTitle,
    Stack,
    TextField,
    Typography,
    useMediaQuery,
    useTheme,
} from '@mui/material';
import {
    useEffect,
    useRef,
    useState,
    type KeyboardEvent,
    type PointerEvent,
    type ReactNode,
} from 'react';
import { highestKey, lowestKey, type CurveValue, type SettingInfo } from '@piano-lab/web-api';
import {
    addPoint,
    gridValues,
    isBlackKey,
    keyName,
    movePoint,
    plotRange,
    removePoint,
    roundValue,
    shownAt,
    type Points,
} from './curves.ts';
import { usePiano, useSender } from './piano.tsx';
import { confirmWithinMs, formatValue, sendEveryMs, Throttle } from './SettingSlider.tsx';

/** How long a point is held to remove it, in milliseconds. */
export const holdToRemoveMs = 600;
/** How far a finger may wander while holding a point before it counts as a drag, in pixels. */
const holdSlackPx = 8;

/** Whether `value` is a curve's points. */
function isPoints(value: unknown): value is CurveValue {
    return Array.isArray(value) && value.length > 0 && value.every((point) => Array.isArray(point));
}

interface Props {
    /** The setting, e.g. `hammer.mass`. */
    name: string;
    /** What people call it, e.g. Hammer mass. */
    label: string;
}

/** The setting's summary and drawing, which opens its editor; nothing until it has arrived. */
export function CurveSetting({ name, label }: Props): ReactNode {
    const info = usePiano((state) => state.schema[name]);
    const current = usePiano((state) => state.settings[name]);
    const [open, setOpen] = useState(false);
    if (info?.kind !== 'curve' || !isPoints(current)) return null;
    const first = current[0];
    const last = current.at(-1);
    const summary =
        current.length === 1 || first === undefined || last === undefined
            ? formatValue(first?.[1] ?? 0, info.unit)
            : `${formatValue(first[1], info.unit)} at ${keyName(first[0])} to ${formatValue(last[1], info.unit)} at ${keyName(last[0])}, ${String(current.length)} points`;
    return (
        <Box>
            <ButtonBase
                onClick={() => setOpen(true)}
                aria-label={`Edit ${label}: ${summary}`}
                title={info.description}
                sx={{
                    width: '100%',
                    justifyContent: 'space-between',
                    textAlign: 'left',
                    borderRadius: 1,
                    p: 1,
                    gap: 2,
                }}
            >
                <Box>
                    <Typography variant="subtitle1" component="span" sx={{ display: 'block' }}>
                        {label}
                    </Typography>
                    <Typography variant="body2" color="text.secondary" component="span">
                        {summary}
                    </Typography>
                </Box>
                <Thumbnail points={current} integer={info.integer} />
            </ButtonBase>
            {open && (
                <CurveEditor
                    name={name}
                    label={label}
                    info={info}
                    current={current}
                    onClose={() => setOpen(false)}
                />
            )}
        </Box>
    );
}

/** The curve, small: its shape on its own scale. */
function Thumbnail({ points, integer }: { points: Points; integer: boolean }): ReactNode {
    const width = 96;
    const height = 36;
    const logs = points.map(([, value]) => Math.log(value));
    const low = Math.min(...logs);
    const high = Math.max(...logs);
    const span = high - low || 1;
    const path = keys()
        .map((key) => {
            const x = ((key - lowestKey) / (highestKey - lowestKey)) * width;
            const y =
                high === low
                    ? height / 2
                    : height - ((Math.log(shownAt(points, key, integer)) - low) / span) * height;
            return `${x.toFixed(1)},${y.toFixed(1)}`;
        })
        .join(' ');
    return (
        <Box
            component="svg"
            viewBox={`-2 -2 ${String(width + 4)} ${String(height + 4)}`}
            aria-hidden="true"
            sx={{ width, height, flexShrink: 0, color: 'primary.main' }}
        >
            <polyline points={path} fill="none" stroke="currentColor" strokeWidth={2} />
        </Box>
    );
}

/** Every key, A0 to C8. */
function keys(): number[] {
    return Array.from({ length: highestKey - lowestKey + 1 }, (_, i) => lowestKey + i);
}

// The editor's plot, in its own units (the drawing scales to fit).
const plotWidth = 880;
const plotHeight = 320;
const left = 64; // room for the values
const right = 12;
const top = 12;
const keyboardHeight = 44;
const bottom = top + plotHeight;
const keyWidth = (plotWidth - left - right) / (highestKey - lowestKey + 1);
const viewHeight = bottom + keyboardHeight + 30;
/** The most the points are enlarged on a small screen, and the labels (which must fit beside the plot). */
const maxScale = 2.5;
const maxTextScale = 1.6;

/** The plot's size and where its keys are, for tests that point at it. */
export const plotGeometry = {
    width: plotWidth,
    height: viewHeight,
    left,
    top,
    plotHeight,
    keyWidth,
};

/** The x of the middle of `key`'s column. */
function xOf(key: number): number {
    return left + (key - lowestKey + 0.5) * keyWidth;
}

/** The key whose column holds `x`. */
function keyAt(x: number): number {
    return lowestKey + Math.floor((x - left) / keyWidth);
}

interface EditorProps {
    name: string;
    label: string;
    info: SettingInfo;
    current: CurveValue;
    onClose: () => void;
}

/** Where a point being dragged started, to tell a drag from a hold. */
interface Drag {
    index: number;
    pointerId: number;
    startX: number;
    startY: number;
    moved: boolean;
    holdTimer: ReturnType<typeof setTimeout> | undefined;
}

function CurveEditor({ name, label, info, current, onClose }: EditorProps): ReactNode {
    const theme = useTheme();
    const narrow = useMediaQuery(theme.breakpoints.down('sm'));
    const sender = useSender();
    const min = info.min ?? 1e-9;
    const max = info.max ?? 1e9;
    // While a point is dragged (`live`), the editor shows its own points; once let go, it keeps
    // showing them until piano-lab's value moves on from the one it had (`from`), so it doesn't
    // snap back for a moment. If piano-lab refused them, it then goes back to the value it has.
    const [edited, setEdited] = useState<
        { points: Points; from: unknown; live: boolean } | undefined
    >();
    const [selected, setSelected] = useState(0);
    const [throttle] = useState(() => new Throttle(sendEveryMs));
    const confirmTimer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
    const drag = useRef<Drag | undefined>(undefined);
    // The plot, once drawn: the dialog draws its contents a moment after it opens.
    const [plot, setPlot] = useState<SVGSVGElement | null>(null);
    const points: Points =
        edited !== undefined && (edited.live || edited.from === current) ? edited.points : current;
    // The scale holds still while a point is dragged, so the point stays under the finger; it
    // fits piano-lab's curve again when that changes (here, or from another device).
    const [range, setRange] = useState(() => plotRange(points, min, max));
    useEffect(() => {
        if (drag.current === undefined) setRange(plotRange(current, min, max));
    }, [current, min, max]);

    // How many of the plot's units a screen pixel is: on a phone the plot is drawn small, so the
    // points and labels are drawn bigger in its units, to stay finger-sized and readable.
    const [scale, setScale] = useState(1);
    useEffect(() => {
        const element = plot;
        if (element === null) return undefined;
        const observer = new ResizeObserver(() => {
            const width = element.getBoundingClientRect().width;
            setScale(width > 0 ? Math.min(Math.max(plotWidth / width, 1), maxScale) : 1);
        });
        observer.observe(element);
        return () => observer.disconnect();
    }, [plot]);
    const fontSize = 13 * Math.min(scale, maxTextScale);

    useEffect(
        () => () => {
            throttle.cancel();
            clearTimeout(confirmTimer.current);
            clearTimeout(drag.current?.holdTimer);
        },
        [throttle],
    );

    const [low, high] = range;
    const yOf = (value: number) =>
        top + (1 - Math.log(value / low) / Math.log(high / low)) * plotHeight;
    const valueAt = (y: number) => {
        const value = low * (high / low) ** (1 - (y - top) / plotHeight);
        return info.integer ? Math.round(value) : roundValue(value);
    };

    /** Shows `next` and sends it: now, or (while dragging) at most every `sendEveryMs`. */
    const change = (next: Points, now: boolean) => {
        setEdited({ points: next, from: current, live: !now });
        const send = () =>
            sender.setSettings({
                [name]: next.map(([k, v]): [number, number] => [k, v]),
            });
        if (now) {
            throttle.now(send);
            clearTimeout(confirmTimer.current);
            confirmTimer.current = setTimeout(() => setEdited(undefined), confirmWithinMs);
        } else {
            clearTimeout(confirmTimer.current);
            throttle.run(send);
        }
    };
    /** A change is finished: the scale fits the curve again. */
    const settle = (next: Points) => {
        change(next, true);
        setRange(plotRange(next, min, max));
    };

    // The points and how to settle a change as of the last render, for the hold timer.
    const latest = useRef({ points, settle });
    useEffect(() => {
        latest.current = { points, settle };
    });

    /** Where a pointer is, in the plot's own units. */
    const plotPoint = (event: PointerEvent) => {
        const box = plot?.getBoundingClientRect();
        if (box === undefined || box.width === 0 || box.height === 0) return { x: 0, y: 0 };
        return {
            x: ((event.clientX - box.left) / box.width) * plotWidth,
            y: ((event.clientY - box.top) / box.height) * viewHeight,
        };
    };

    const startDrag = (event: PointerEvent, index: number) => {
        event.preventDefault();
        (event.currentTarget as Element).setPointerCapture?.(event.pointerId);
        setSelected(index);
        clearTimeout(drag.current?.holdTimer);
        const started: Drag = {
            index,
            pointerId: event.pointerId,
            startX: event.clientX,
            startY: event.clientY,
            moved: false,
            holdTimer: undefined,
        };
        // Held without moving, by a finger or a pen: the point is removed, from the curve as it
        // is by then. A mouse pressed while deciding where to go mustn't lose its point: it has
        // Delete and the Remove point button.
        if (event.pointerType !== 'mouse') {
            started.holdTimer = setTimeout(() => {
                if (drag.current === started && !started.moved) {
                    drag.current = undefined;
                    const next = removePoint(latest.current.points, index);
                    setSelected(Math.min(index, next.length - 1));
                    latest.current.settle(next);
                }
            }, holdToRemoveMs);
        }
        drag.current = started;
    };

    const onPointerMove = (event: PointerEvent) => {
        const held = drag.current;
        if (held?.pointerId !== event.pointerId) return;
        if (
            !held.moved &&
            Math.hypot(event.clientX - held.startX, event.clientY - held.startY) < holdSlackPx
        ) {
            return;
        }
        held.moved = true;
        clearTimeout(held.holdTimer);
        const { x, y } = plotPoint(event);
        change(movePoint(points, held.index, keyAt(x), valueAt(y), min, max), false);
    };

    const endDrag = (event: PointerEvent) => {
        const held = drag.current;
        if (held?.pointerId !== event.pointerId) return;
        clearTimeout(held.holdTimer);
        drag.current = undefined;
        if (held.moved) settle(points);
    };

    /**
     * A tap on the plot, away from the points: a point there. On a key that has one already (a
     * curve written key by key has one on every key), that point is chosen instead, so its value
     * can be typed or nudged.
     */
    const onPlotDown = (event: PointerEvent) => {
        const { x, y } = plotPoint(event);
        if (x < left || x > plotWidth - right || y < top || y > bottom) return;
        const added = addPoint(points, keyAt(x), valueAt(y), min, max);
        if (added === undefined) {
            const key = Math.round(keyAt(x));
            const there = points.findIndex(([k]) => k === key);
            if (there >= 0) setSelected(there);
            return;
        }
        change(added.points, true);
        setSelected(added.index);
    };

    /** The arrows move the chosen point a key, or its value a little (more with Shift). */
    const onPointKey = (event: KeyboardEvent, index: number) => {
        const point = points[index];
        if (point === undefined) return;
        const [key, value] = point;
        const factor = event.shiftKey ? 1.25 : 1.02;
        const moves: Record<string, [number, number]> = {
            ArrowLeft: [key - 1, value],
            ArrowRight: [key + 1, value],
            // A count steps by one; other values by a share of themselves.
            ArrowUp: [key, info.integer ? value + 1 : roundValue(value * factor)],
            ArrowDown: [key, info.integer ? value - 1 : roundValue(value / factor)],
        };
        const move = moves[event.key];
        if (move !== undefined) {
            event.preventDefault();
            settle(movePoint(points, index, move[0], move[1], min, max));
        } else if (event.key === 'Delete' || event.key === 'Backspace') {
            event.preventDefault();
            const next = removePoint(points, index);
            setSelected(Math.min(index, next.length - 1));
            settle(next);
        }
    };

    const chosen = Math.min(selected, points.length - 1);
    const chosenPoint = points[chosen];
    const unit = info.unit;
    const describe = (value: number) => formatValue(value, unit);
    const path = keys()
        .map(
            (key) => `${xOf(key).toFixed(1)},${yOf(shownAt(points, key, info.integer)).toFixed(1)}`,
        )
        .join(' ');
    const builtIn = isPoints(info.defaultValue) ? info.defaultValue : undefined;

    return (
        <Dialog open onClose={onClose} fullScreen={narrow} fullWidth maxWidth="md">
            <DialogTitle>{label}</DialogTitle>
            <DialogContent>
                <Typography variant="body2" color="text.secondary" sx={{ mb: 1 }}>
                    {info.description}. Drag a point to move it, tap to add one, hold one to remove
                    it.
                </Typography>
                <Box
                    component="svg"
                    ref={setPlot}
                    viewBox={`0 0 ${String(plotWidth)} ${String(viewHeight)}`}
                    aria-label={`${label} along the keyboard`}
                    onPointerMove={onPointerMove}
                    onPointerUp={endDrag}
                    onPointerCancel={endDrag}
                    sx={{
                        width: '100%',
                        height: 'auto',
                        touchAction: 'none',
                        userSelect: 'none',
                    }}
                >
                    <rect
                        data-testid="curve-plot"
                        x={left}
                        y={top}
                        width={plotWidth - left - right}
                        height={plotHeight}
                        fill={theme.palette.action.hover}
                        onPointerDown={onPlotDown}
                    />
                    {gridValues(low, high).map((value) => (
                        <g key={value} pointerEvents="none">
                            <line
                                x1={left}
                                x2={plotWidth - right}
                                y1={yOf(value)}
                                y2={yOf(value)}
                                stroke={theme.palette.divider}
                            />
                            <text
                                x={left - 6}
                                y={yOf(value) + fontSize / 3}
                                textAnchor="end"
                                fontSize={fontSize}
                                fill={theme.palette.text.secondary}
                            >
                                {describe(value)}
                            </text>
                        </g>
                    ))}
                    <Keys fontSize={fontSize} />
                    <polyline
                        points={path}
                        fill="none"
                        stroke={theme.palette.primary.main}
                        strokeWidth={3}
                        pointerEvents="none"
                    />
                    {points.map(([key, value], index) => (
                        <g
                            // By place, not key: a point moved to another key stays the same
                            // element, keeping hold of the pointer and the focus. Points never
                            // pass each other, so a place is always the same point.
                            // oxlint-disable-next-line react/no-array-index-key
                            key={index}
                            // An SVG shape can't be a <button>, so this is a button by its role.
                            // oxlint-disable-next-line jsx-a11y/prefer-tag-over-role
                            role="button"
                            tabIndex={0}
                            aria-label={`Point ${String(index + 1)}: ${keyName(key)}, ${describe(value)}`}
                            aria-pressed={index === chosen}
                            onPointerDown={(event) => startDrag(event, index)}
                            onFocus={() => setSelected(index)}
                            onKeyDown={(event) => onPointKey(event, index)}
                            style={{ cursor: 'grab', outline: 'none' }}
                        >
                            {/* A target bigger than the point, for fingers. */}
                            <circle
                                cx={xOf(key)}
                                cy={yOf(value)}
                                r={22 * scale}
                                fill="transparent"
                            />
                            <circle
                                cx={xOf(key)}
                                cy={yOf(value)}
                                r={(index === chosen ? 11 : 9) * scale}
                                fill={
                                    index === chosen
                                        ? theme.palette.secondary.main
                                        : theme.palette.primary.main
                                }
                                stroke={theme.palette.background.paper}
                                strokeWidth={2}
                            />
                        </g>
                    ))}
                </Box>
                {chosenPoint !== undefined && (
                    <PointFields
                        key={`${String(chosen)}:${String(chosenPoint[0])}:${String(chosenPoint[1])}`}
                        index={chosen}
                        point={chosenPoint}
                        unit={unit}
                        min={min}
                        max={max}
                        integer={info.integer}
                        canRemove={points.length > 1}
                        onMove={(key, value) =>
                            settle(movePoint(points, chosen, key, value, min, max))
                        }
                        onRemove={() => {
                            const next = removePoint(points, chosen);
                            setSelected(Math.min(chosen, next.length - 1));
                            settle(next);
                        }}
                    />
                )}
            </DialogContent>
            <DialogActions>
                {builtIn !== undefined && (
                    <Button
                        onClick={() => {
                            setSelected(0);
                            settle(builtIn);
                        }}
                    >
                        Reset to built-in
                    </Button>
                )}
                <Button variant="contained" onClick={onClose}>
                    Done
                </Button>
            </DialogActions>
        </Dialog>
    );
}

/** The keyboard under the plot, with each C named. */
function Keys({ fontSize }: { fontSize: number }): ReactNode {
    const theme = useTheme();
    return (
        <g pointerEvents="none" aria-hidden="true">
            {keys().map((key) => (
                <g key={key}>
                    <rect
                        x={left + (key - lowestKey) * keyWidth}
                        y={bottom + 4}
                        width={keyWidth}
                        height={keyboardHeight}
                        fill={
                            isBlackKey(key)
                                ? theme.palette.text.primary
                                : theme.palette.background.paper
                        }
                        stroke={theme.palette.divider}
                    />
                    {key % 12 === 0 && (
                        <text
                            x={xOf(key)}
                            y={bottom + keyboardHeight + 4 + fontSize}
                            textAnchor="middle"
                            fontSize={fontSize}
                            fill={theme.palette.text.secondary}
                        >
                            {keyName(key)}
                        </text>
                    )}
                </g>
            ))}
        </g>
    );
}

interface PointFieldsProps {
    index: number;
    point: readonly [number, number];
    unit: string;
    min: number;
    max: number;
    /** Values must be whole numbers. */
    integer: boolean;
    canRemove: boolean;
    onMove: (key: number, value: number) => void;
    onRemove: () => void;
}

/** The chosen point's key and value as numbers to type, and a button to remove it. */
function PointFields({
    index,
    point,
    unit,
    min,
    max,
    integer,
    canRemove,
    onMove,
    onRemove,
}: PointFieldsProps): ReactNode {
    const [key, value] = point;
    const [keyText, setKeyText] = useState(String(key));
    const [valueText, setValueText] = useState(String(value));
    const typedKey = Number(keyText);
    const typedValue = Number(valueText);
    const keyProblem =
        keyText.trim() === '' ||
        !Number.isInteger(typedKey) ||
        typedKey < lowestKey ||
        typedKey > highestKey
            ? `A key from ${String(lowestKey)} (A0) to ${String(highestKey)} (C8)`
            : undefined;
    const valueProblem =
        valueText.trim() === '' ||
        !(typedValue >= min && typedValue <= max) ||
        (integer && !Number.isInteger(typedValue))
            ? `${integer ? 'A whole number from' : 'From'} ${formatValue(min, unit)} to ${formatValue(max, unit)}`
            : undefined;
    // Only what was typed is set: leaving a field untouched changes nothing.
    const commit = () => {
        const typed = keyText !== String(key) || valueText !== String(value);
        if (typed && keyProblem === undefined && valueProblem === undefined) {
            onMove(typedKey, typedValue);
        }
    };
    /** Enter in a field sets the point, as leaving it does. */
    const onEnter = (event: KeyboardEvent) => {
        if (event.key === 'Enter') commit();
    };
    return (
        <Stack
            direction={{ xs: 'column', sm: 'row' }}
            spacing={2}
            sx={{ mt: 2, alignItems: { sm: 'flex-start' } }}
        >
            <Typography variant="subtitle2" component="h3" sx={{ pt: { sm: 2 } }}>
                Point {index + 1}
            </Typography>
            <TextField
                label="Key"
                value={keyText}
                onChange={(event) => setKeyText(event.target.value)}
                onBlur={commit}
                onKeyDown={onEnter}
                error={keyProblem !== undefined}
                helperText={keyProblem ?? keyName(typedKey)}
                slotProps={{ htmlInput: { inputMode: 'numeric' } }}
            />
            <TextField
                label={unit === '' ? 'Value' : `Value (${unit})`}
                value={valueText}
                onChange={(event) => setValueText(event.target.value)}
                onBlur={commit}
                onKeyDown={onEnter}
                error={valueProblem !== undefined}
                helperText={valueProblem ?? ' '}
                slotProps={{ htmlInput: { inputMode: 'decimal' } }}
            />
            <Button onClick={onRemove} disabled={!canRemove} sx={{ mt: { sm: 1 } }}>
                Remove point
            </Button>
        </Stack>
    );
}
