// A QR code, drawn as SVG. uqr (the one place it's used) works out which squares are dark; they're
// drawn here as one path, always dark on white, the way phone cameras read them best, in dark
// mode too.

import { useMemo, type ReactNode } from 'react';
import { encode } from 'uqr';

interface Props {
    /** What the code holds. */
    text: string;
    /** What it is, for screen readers. */
    label: string;
    /** Its width and height on screen, in CSS pixels. */
    size?: number;
}

/** The SVG path of `text`'s dark squares, each 1 unit, and the code's width in units. */
export function qrPath(text: string): { path: string; width: number } {
    // M: a middle level of error correction, enough for a phone screen's glare. The border is
    // the quiet zone scanners need around the code.
    const { data, size } = encode(text, { ecc: 'M', border: 2 });
    const squares: string[] = [];
    data.forEach((row, y) => {
        row.forEach((dark, x) => {
            if (dark) squares.push(`M${x} ${y}h1v1h-1z`);
        });
    });
    return { path: squares.join(''), width: size };
}

export function QrCode({ text, label, size = 220 }: Props): ReactNode {
    const { path, width } = useMemo(() => qrPath(text), [text]);
    return (
        <svg
            role="img"
            aria-label={label}
            width={size}
            height={size}
            viewBox={`0 0 ${width} ${width}`}
            shapeRendering="crispEdges"
        >
            <rect width={width} height={width} fill="#fff" />
            <path d={path} fill="#000" />
        </svg>
    );
}
