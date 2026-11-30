"""Measuring a sound: its level over time, where notes start, their partials and pitches, and how
they decay.

Levels are in dB where a full-scale sine is 0 dB, so a sine of amplitude A measures 20·log10(A)
both as a level and as a partial. Every function is deterministic: the same samples always give
the same answer.
"""

import math
from dataclasses import dataclass

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view
from numpy.typing import NDArray
from scipy.ndimage import maximum_filter1d
from scipy.signal import fftconvolve, find_peaks
from scipy.signal.windows import blackmanharris, hann

from .audio import Audio, Samples

#: The quietest level measured, in dB; anything quieter counts as silence.
FLOOR_DB = -120.0
#: How long a stretch each point of the level curve measures, in seconds.
LEVEL_WINDOW = 0.05

_NOTE_NAMES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")


def _to_db(power_or_amplitude: Samples, *, power: bool) -> Samples:
    floor = 10.0 ** (FLOOR_DB / (10.0 if power else 20.0))
    scale = 10.0 if power else 20.0
    result: Samples = scale * np.log10(np.maximum(power_or_amplitude, floor))
    return result


def _frames(samples: Samples, length: int, hop: int) -> Samples:
    """Overlapping frames of `length` samples, `hop` apart; the last partial frame is padded."""
    count = max(1, math.ceil(max(len(samples) - length, 0) / hop) + 1)
    padded = np.zeros((count - 1) * hop + length)
    padded[: len(samples)] = samples
    return sliding_window_view(padded, length)[::hop]


# --- Level ---------------------------------------------------------------------------------------


@dataclass(frozen=True)
class Level:
    """The level over time: `db[i]` is the level around `times[i]` seconds."""

    times: Samples
    db: Samples


def level(audio: Audio, window: float = LEVEL_WINDOW, hop: float = 0.005) -> Level:
    """The level over time, from the Hann-weighted mean square of each `window` seconds.

    The 50 ms window keeps the ripple of a held A0 (27.5 Hz) well under a decibel.
    """
    length = max(2, round(window * audio.rate))
    step = max(1, round(hop * audio.rate))
    weights = hann(length, sym=False)
    frames = _frames(audio.samples, length, step)
    mean_square = (frames**2 @ weights) / weights.sum()
    times = (np.arange(len(frames)) * step + length / 2) / audio.rate
    return Level(times=times, db=_to_db(2.0 * mean_square, power=True))


# --- Onsets --------------------------------------------------------------------------------------


#: How strongly spectral flux compresses levels: a bin at -60 dB counts about 0.7, and one
#: at -100 dB 0.01.
_COMPRESSION = 1000.0
#: The least a bin must grow to count towards an onset: about 3 dB for a loud bin.
_LEAST_GROWTH = 0.3


def _flux(samples: Samples, length: int, hop: int, *, steady: bool = True) -> Samples:
    """Spectral flux: how much the spectrum grew from each frame to the next, summed over bins.
    Frame i ends at sample i·hop, so a sound starting at sample s first shows in the frame ending
    just after s."""
    padded = np.concatenate([np.zeros(length), samples])
    window = hann(length, sym=False)
    frames = _frames(padded, length, hop) * window
    magnitude = np.abs(np.fft.rfft(frames, axis=1)) / (window.sum() / 2.0)
    # Compressed so that loud bins count roughly by their level in dB and quiet ones barely at
    # all: the far, faint leakage of ringing notes and the tails of fading ones flicker from
    # frame to frame, and must never add up to an onset.
    compressed = np.log1p(_COMPRESSION * magnitude)
    # With `steady`, each bin is compared with the loudest of its neighbours a frame earlier
    # (SuperFlux, Böck and Widmer 2013), so partials that beat or wobble between bins don't count
    # as new. Without it, the very first growth shows, for timing.
    before = maximum_filter1d(compressed, 3, axis=1) if steady else compressed
    growth = np.maximum(compressed[1:] - before[:-1], 0.0)
    if steady:
        # And a bin must grow by a few dB to count at all: when a damper stops a note, its
        # spectrum widens a little across many bins, which isn't a new note.
        growth = np.where(growth > _LEAST_GROWTH, growth, 0.0)
    growth = np.concatenate([np.zeros((1, growth.shape[1])), growth])
    flux: Samples = growth.sum(axis=1)
    return flux


def onsets(audio: Audio, min_gap: float = 0.03, threshold: float = 1.0) -> list[float]:
    """When notes start, in seconds: within 5 ms, and late rather than early.

    A note starts where the spectrum suddenly grows (spectral flux). Onsets closer than
    `min_gap` seconds count as one, so the notes of a chord give one onset. A re-strike that
    changes neither pitch nor level isn't heard as an onset, and a note quieter than about
    -55 dB may be missed. The 85 ms frames separate A0's harmonics, so a held bass note never
    looks like a new one.
    """
    coarse_length = 1 << max(1, round(math.log2(0.085 * audio.rate)))  # about 85 ms
    coarse_hop = coarse_length // 8
    flux = _flux(audio.samples, coarse_length, coarse_hop)
    gap = max(1, round(min_gap * audio.rate / coarse_hop))
    peaks, _ = find_peaks(flux, height=threshold, distance=gap)

    # Then, shorter frames slid in small steps over the coarse step that heard it: the note starts
    # at the end of the first frame that grows by a good part of the most any does.
    fine_length = coarse_length // 2  # about 40 ms: shorter frames hear a start sooner
    fine_hop = max(1, fine_length // 128)  # about a third of a millisecond
    found: list[float] = []
    for peak in peaks:
        end = int(peak) * coarse_hop  # the coarse frame ending here heard it first
        begin = max(0, end - 2 * coarse_hop)
        context = max(0, begin - fine_length)
        piece = audio.samples[context : end + coarse_hop]
        fine = _flux(piece, fine_length, fine_hop, steady=False)
        first = (begin - context) // fine_hop  # frames ending before `begin` aren't candidates
        candidates = fine[first:]
        rising = int(np.argmax(candidates >= 0.25 * candidates.max()))
        start = context + (first + rising) * fine_hop
        found.append(start / audio.rate)
    return found


# --- Partials and pitch --------------------------------------------------------------------------


@dataclass(frozen=True)
class Partial:
    """A sinusoidal component: its frequency in hertz and its amplitude in dB, and, when measured
    (see `partial_level`), the time it takes to fall 60 dB."""

    hz: float
    db: float
    t60: float | None = None


def partials(audio: Audio, start: float, length: float, range_db: float = 60.0) -> list[Partial]:
    """The partials sounding from `start` for `length` seconds, lowest first: every spectral
    peak within `range_db` of the strongest, with its frequency and amplitude refined between
    bins. A Blackman-Harris window keeps window leakage below the range."""
    first = max(0, round(start * audio.rate))
    piece = audio.samples[first : first + max(1, round(length * audio.rate))]
    if len(piece) < 16:
        return []
    window = blackmanharris(len(piece), sym=False)
    size = 4 << max(0, math.ceil(math.log2(len(piece))))  # zero-padded 4 times
    magnitude = np.abs(np.fft.rfft(piece * window, size)) / (window.sum() / 2.0)
    db = _to_db(magnitude, power=False)
    floor = max(float(db.max()) - range_db, FLOOR_DB + 20.0)
    peaks, _ = find_peaks(db, height=floor)
    found: list[Partial] = []
    for k in peaks:
        if k == 0 or k == len(db) - 1:
            continue
        below, at, above = db[k - 1], db[k], db[k + 1]
        curve = below - 2.0 * at + above
        offset = 0.5 * (below - above) / curve if curve != 0.0 else 0.0
        hz = (k + offset) * audio.rate / size
        if hz >= 20.0:
            found.append(Partial(hz=float(hz), db=float(at - 0.25 * (below - above) * offset)))
    return found


def partial_level(
    audio: Audio, hz: float, start: float, end: float, *, spacing: float, hop: float = 0.01
) -> Level:
    """The level over time of the one partial at `hz`, from `start` to `end` seconds: the
    amplitude of a Blackman-Harris-windowed DFT taken at exactly `hz`, every `hop` seconds.

    The window is long enough to keep out the partials `spacing` hertz away (its main lobe is
    4 / length wide each side; its side lobes are 92 dB down), and at least `LEVEL_WINDOW`.
    """
    length = max(16, round(max(LEVEL_WINDOW, 4.5 / spacing) * audio.rate))
    step = max(1, round(hop * audio.rate))
    first = max(0, round(start * audio.rate))
    piece = audio.samples[first : max(first, round(end * audio.rate))]
    if len(piece) < length:
        return Level(times=np.zeros(0), db=np.zeros(0))
    window = blackmanharris(length, sym=False)
    # Shifted down by `hz`, the partial sits at 0 Hz, and each window's DFT at `hz` is the shifted
    # signal summed under the window: a correlation with it, done by FFT so the memory used grows
    # with the note, not with the note times the window.
    shifted = piece * np.exp(-2j * np.pi * hz * np.arange(len(piece)) / audio.rate)
    sums = fftconvolve(shifted, window[::-1], mode="valid")[::step]
    amplitude = np.abs(sums) / (window.sum() / 2.0)
    times = start + (np.arange(len(sums)) * step + length / 2) / audio.rate
    return Level(times=times, db=_to_db(amplitude, power=False))


@dataclass(frozen=True)
class Pitch:
    """A pitch in hertz, the nearest equal-tempered note (A4 = 440 Hz) and how far off it is."""

    hz: float
    note: str
    cents: float


def name_pitch(hz: float) -> Pitch:
    """`hz` with its nearest note name, e.g. 440 Hz is A4 + 0 cents."""
    midi = 69.0 + 12.0 * math.log2(hz / 440.0)
    nearest = round(midi)
    name = f"{_NOTE_NAMES[nearest % 12]}{nearest // 12 - 1}"
    return Pitch(hz=hz, note=name, cents=100.0 * (midi - nearest))


def pitches(found: list[Partial], range_db: float = 40.0, tolerance: float = 0.03) -> list[Pitch]:
    """The pitches among `found` partials, lowest first.

    The lowest strong partial (within `range_db` of the strongest) is a pitch, and every partial
    near a whole multiple of it (within `tolerance`, as a fraction) is its overtone; the lowest
    strong partial left is the next pitch, and so on. A note an octave or a twelfth above
    another is heard as its overtone, as a quick listen would.
    """
    if not found:
        return []
    loudest = max(p.db for p in found)
    unexplained = sorted((p for p in found if p.db >= loudest - range_db), key=lambda p: p.hz)
    result: list[Pitch] = []
    while unexplained:
        fundamental = unexplained[0].hz
        result.append(name_pitch(fundamental))

        def overtone(p: Partial, f0: float = fundamental) -> bool:
            ratio = p.hz / f0
            return abs(ratio - round(ratio)) <= tolerance * round(ratio)

        unexplained = [p for p in unexplained if not overtone(p)]
    return result


# --- Decay ---------------------------------------------------------------------------------------


@dataclass(frozen=True)
class DecayStage:
    """A stretch over which the level falls in a straight line (in dB): from `start` to `end`
    seconds, from `start_db` (on the line), at `db_per_s`. `t60` is the time it would take to
    fall 60 dB, or None when it isn't falling (a held, sustained sound)."""

    start: float
    end: float
    start_db: float
    db_per_s: float
    t60: float | None


def _line(times: Samples, db: Samples) -> tuple[float, float, float]:
    """The least-squares line through the points: slope, intercept and squared error."""
    slope, intercept = np.polyfit(times, db, 1)
    error = float(np.sum((db - (slope * times + intercept)) ** 2))
    return float(slope), float(intercept), error


def _stage(times: Samples, db: Samples) -> DecayStage:
    slope, intercept, _ = _line(times, db)
    falling = slope < -0.1
    return DecayStage(
        start=float(times[0]),
        end=float(times[-1]),
        start_db=slope * float(times[0]) + intercept,
        db_per_s=slope,
        t60=-60.0 / slope if falling else None,
    )


def decay(
    curve: Level, start: float, end: float, range_db: float = 70.0, min_stage: float = 0.05
) -> list[DecayStage]:
    """How the sound between `start` and `end` seconds dies away: one straight-line stage, or two
    when the level bends (a held note, then its release after the damper; later, a piano's double
    decay). Measured from the loudest point down to `range_db` below it or the floor.
    """
    inside = (curve.times >= start) & (curve.times <= end)
    times, db = curve.times[inside], curve.db[inside]
    if len(times) < 2:
        return []
    peak = int(np.argmax(db))
    times, db = times[peak:], db[peak:]
    audible = db > max(float(db[0]) - range_db, FLOOR_DB + 10.0)
    last = len(audible) if audible.all() else int(np.argmin(audible))
    times, db = times[:last], db[:last]
    shortest = max(5, math.ceil(min_stage / float(np.median(np.diff(curve.times)))))
    if len(times) < shortest:
        return []

    _, _, one_line = _line(times, db)
    splits = np.arange(shortest, len(times) - shortest + 1)
    if len(splits) > 0:
        two_lines = _split_errors(times, db, splits)
        best = int(np.argmin(two_lines))
        # Two stages only when one line clearly doesn't fit (over 0.5 dB rms) and two do far
        # better.
        if two_lines[best] < 0.25 * one_line and one_line > len(times) * 0.5**2:
            split = int(splits[best])
            return [_stage(times[:split], db[:split]), _stage(times[split:], db[split:])]
    return [_stage(times, db)]


def _split_errors(times: Samples, db: Samples, splits: NDArray[np.int64]) -> Samples:
    """For each split point, the squared error of the best line before it plus the best line from
    it on, all at once from running sums."""
    x = times - times[0]
    y = db - db[0]
    zero = np.zeros(1)
    sums = {
        name: np.concatenate([zero, np.cumsum(values)])
        for name, values in {
            "n": np.ones_like(x),
            "x": x,
            "y": y,
            "xx": x * x,
            "xy": x * y,
            "yy": y * y,
        }.items()
    }

    def error(lo: NDArray[np.int64], hi: NDArray[np.int64]) -> Samples:
        n, sx, sy, sxx, sxy, syy = (
            sums[k][hi] - sums[k][lo] for k in ("n", "x", "y", "xx", "xy", "yy")
        )
        spread_x = sxx - sx * sx / n
        spread_xy = sxy - sx * sy / n
        spread_y = syy - sy * sy / n
        result: Samples = np.maximum(spread_y - spread_xy**2 / spread_x, 0.0)
        return result

    begin = np.zeros_like(splits)
    end = np.full_like(splits, len(times))
    return error(begin, splits) + error(splits, end)
