"""Drawing a render: its constant-Q spectrogram above its level curve, with each note's onset,
pitch and decay marked. Sized for an agent to read (1600 by 1000 pixels)."""

import math
from pathlib import Path

import matplotlib as mpl

mpl.use("Agg")  # draws to files only; never opens a window
import matplotlib.pyplot as plt
import numpy as np
from numpy.lib.stride_tricks import sliding_window_view
from scipy.signal.windows import hann

from .audio import Audio, Samples
from .measure import FLOOR_DB
from .report import Report

#: Shown below the loudest point of the spectrogram, in dB.
RANGE_DB = 90.0
#: At most this many columns are drawn; longer renders keep each column's loudest values.
MOST_COLUMNS = 1600
#: Each column is at least this long, in seconds.
SHORTEST_COLUMN = 0.001
#: Rows drawn per octave, from `LOWEST_HZ`, in bands that share a window.
ROWS_PER_OCTAVE = 48
ROWS_PER_BAND = 12
LOWEST_HZ = 20.0
#: Each band's window lasts this many periods of its lowest frequency, enough to part notes a
#: semitone apart (a Hann window's main lobe is 2 / length wide each side)...
CYCLES = 34.0
#: ...but no longer than this, nor shorter than this, in seconds.
LONGEST_WINDOW = 0.4
SHORTEST_WINDOW = 0.001
#: Frames are taken this many times per window, at least.
OVERLAP = 8
#: Frames are transformed this many at a time, to bound the memory used.
CHUNK = 256


def _band(
    samples: Samples, rate: int, length: int, hop: int, rows: Samples
) -> tuple[Samples, Samples]:
    """One band's rows: a Hann STFT of `length`-sample windows centred every `hop` samples
    from 0, its magnitude read at the frequencies `rows`. Frame times and magnitudes."""
    padded = np.concatenate([np.zeros(length // 2), samples, np.zeros(length)])
    count = len(samples) // hop + 1
    frames = sliding_window_view(padded, length)[::hop][:count]
    window = hann(length, sym=False)
    size = 2 * length  # zero-padded twice, so reading between bins is close enough
    bins = rows * size / rate
    magnitude = np.empty((len(frames), len(rows)))
    for begin in range(0, len(frames), CHUNK):
        spectrum = np.abs(np.fft.rfft(frames[begin : begin + CHUNK] * window, size, axis=1))
        below = np.minimum(np.floor(bins).astype(int), size // 2 - 1)
        share = bins - below
        magnitude[begin : begin + CHUNK] = (
            spectrum[:, below] * (1.0 - share) + spectrum[:, below + 1] * share
        )
    return np.arange(count) * hop / rate, magnitude / (window.sum() / 2.0)


def constant_q(audio: Audio) -> tuple[Samples, Samples, Samples]:
    """A constant-Q spectrogram: column times, row frequencies (`ROWS_PER_OCTAVE` a log-spaced
    octave from 20 Hz) and levels in dB (a full-scale sine at 0).

    Each quarter octave has its own window, `CYCLES` periods of its lowest frequency long, so a
    partial is a line of the same width in semitones wherever it is, and onsets blur only by about
    the window: 50 ms around 700 Hz, 6 ms around 6 kHz (and up to `LONGEST_WINDOW` in the low bass,
    where telling a note's partials apart needs it). Each column keeps the loudest of the frames
    it spans, so a short attack still shows on a long render.
    """
    top = min(20_000.0, audio.rate / 2.0)
    bands = max(1, math.ceil(math.log2(top / LOWEST_HZ) * ROWS_PER_OCTAVE / ROWS_PER_BAND))
    columns = max(1, min(MOST_COLUMNS, math.ceil(audio.duration / SHORTEST_COLUMN)))
    column = max(audio.duration, 1e-3) / columns
    times = (np.arange(columns, dtype=np.float64) + 0.5) * column
    freqs: list[Samples] = []
    levels: list[Samples] = []
    for band in range(bands):
        lowest = LOWEST_HZ * 2.0 ** (band * ROWS_PER_BAND / ROWS_PER_OCTAVE)
        rows = lowest * 2.0 ** (np.arange(ROWS_PER_BAND) / ROWS_PER_OCTAVE)
        rows = rows[rows <= top]
        if len(rows) == 0:
            break
        seconds = min(LONGEST_WINDOW, max(SHORTEST_WINDOW, CYCLES / lowest))
        length = max(16, round(seconds * audio.rate))
        hop = max(1, length // OVERLAP)
        frame_times, magnitude = _band(audio.samples, audio.rate, length, hop, rows)
        # The loudest of the frames within each column; where frames are further apart than
        # columns, read between the two nearest.
        first = np.minimum(np.searchsorted(frame_times, times - column / 2.0), len(frame_times) - 1)
        if hop <= column * audio.rate:
            pooled = np.maximum.reduceat(magnitude, first, axis=0)
        else:
            at = np.minimum(times * audio.rate / hop, len(frame_times) - 1.0)
            below = np.minimum(np.floor(at).astype(int), max(len(frame_times) - 2, 0))
            share = np.clip(at - below, 0.0, 1.0)[:, None]
            above = np.minimum(below + 1, len(frame_times) - 1)
            pooled = magnitude[below] * (1.0 - share) + magnitude[above] * share
        freqs.append(rows)
        levels.append(pooled)
    magnitude = np.concatenate(levels, axis=1)
    db: Samples = 20.0 * np.log10(np.maximum(magnitude, 10.0 ** (FLOOR_DB / 20.0)))
    return times, np.concatenate(freqs), db


def draw(audio: Audio, report: Report, path: Path) -> None:
    """Writes the picture of `audio` and its `report` to `path` (PNG)."""
    times, freqs, db = constant_q(audio)
    top = min(20_000.0, audio.rate / 2.0)
    loudest = float(db.max()) if db.size else 0.0

    figure, (above, below) = plt.subplots(
        2, 1, figsize=(16, 10), dpi=100, sharex=True, height_ratios=[3, 1], layout="constrained"
    )
    mesh = above.pcolormesh(
        times,
        freqs,
        db.T,
        vmin=loudest - RANGE_DB,
        vmax=loudest,
        cmap="magma",
        shading="nearest",
        rasterized=True,
    )
    above.set_yscale("log")
    above.set_ylim(20.0, top)
    above.set_ylabel("Frequency (Hz)")
    above.set_title("Constant-Q spectrogram (dB, a full-scale sine = 0)")
    figure.colorbar(mesh, ax=above, pad=0.01)

    below.plot(report.level.times, report.level.db, color="black", linewidth=1.0, label="level")
    peak = max(float(report.level.db.max()), -60.0) if report.level.db.size else 0.0
    below.set_ylim(peak - 100.0, peak + 6.0)
    below.set_ylabel("Level (dB)")
    below.set_xlabel("Time (s)")
    below.grid(alpha=0.3)

    for note in report.notes:
        names = " ".join(p.note for p in note.pitches) or "?"
        for axis in (above, below):
            axis.axvline(note.onset, color="cyan", linewidth=0.8, linestyle="--")
        above.text(note.onset, top, f" {names}", color="cyan", va="top", fontsize=11)
        for stage in note.decay:
            span = np.array([stage.start, stage.end])
            line = stage.start_db + stage.db_per_s * (span - stage.start)
            below.plot(span, line, color="tab:red")
            label = "held" if stage.t60 is None else f"T60 {stage.t60:.2f} s"
            below.text(stage.start, stage.start_db + 2.0, label, color="tab:red", fontsize=10)

    below.set_xlim(0.0, max(audio.duration, 1e-3))
    figure.savefig(path)
    plt.close(figure)
