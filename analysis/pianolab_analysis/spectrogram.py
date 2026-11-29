"""Drawing a render: its spectrogram above its level curve, with each note's onset, pitch and decay
marked. Sized for an agent to read (1600 by 1000 pixels)."""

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


def _spectrum_over_time(audio: Audio) -> tuple[Samples, Samples, Samples]:
    """Times, frequencies and levels (in dB, a full-scale sine at 0) of an 85 ms Hann STFT:
    fine enough in frequency to separate A0's harmonics."""
    length = 1 << max(1, round(math.log2(0.085 * audio.rate)))
    hop = length // 8
    padded = np.concatenate([np.zeros(length // 2), audio.samples, np.zeros(length)])
    window = hann(length, sym=False)
    frames = sliding_window_view(padded, length)[::hop][: len(audio.samples) // hop + 1]
    magnitude = np.abs(np.fft.rfft(frames * window, axis=1)) / (window.sum() / 2.0)
    db = 20.0 * np.log10(np.maximum(magnitude, 10.0 ** (FLOOR_DB / 20.0)))
    times = np.arange(len(frames)) * hop / audio.rate
    freqs = np.fft.rfftfreq(length, 1.0 / audio.rate)
    columns = math.ceil(len(frames) / MOST_COLUMNS)
    if columns > 1:
        usable = len(frames) // columns * columns
        db = db[:usable].reshape(-1, columns, db.shape[1]).max(axis=1)
        times = times[:usable:columns]
    return times, freqs, db


def draw(audio: Audio, report: Report, path: Path) -> None:
    """Writes the picture of `audio` and its `report` to `path` (PNG)."""
    times, freqs, db = _spectrum_over_time(audio)
    top = min(20_000.0, audio.rate / 2.0)
    shown = (freqs >= 20.0) & (freqs <= top)
    loudest = float(db.max()) if db.size else 0.0

    figure, (above, below) = plt.subplots(
        2, 1, figsize=(16, 10), dpi=100, sharex=True, height_ratios=[3, 1], layout="constrained"
    )
    mesh = above.pcolormesh(
        times,
        freqs[shown],
        db[:, shown].T,
        vmin=loudest - RANGE_DB,
        vmax=loudest,
        cmap="magma",
        shading="nearest",
        rasterized=True,
    )
    above.set_yscale("log")
    above.set_ylim(20.0, top)
    above.set_ylabel("Frequency (Hz)")
    above.set_title("Spectrogram (dB, a full-scale sine = 0)")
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
