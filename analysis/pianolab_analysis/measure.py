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
    (see `partial_level`), the time it takes to fall 60 dB and how often it beats."""

    hz: float
    db: float
    t60: float | None = None
    #: How often it beats, in hertz (see `beats`), when measured and it does.
    beat_hz: float | None = None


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
    """A pitch in hertz, the nearest equal-tempered note (A4 = 440 Hz) and how far off it is.

    `inharmonicity` is the note's inharmonicity coefficient B, fitted to its overtones (see
    `pitches`), or None when it has too few to tell.
    """

    hz: float
    note: str
    cents: float
    inharmonicity: float | None = None


def name_pitch(hz: float, inharmonicity: float | None = None) -> Pitch:
    """`hz` with its nearest note name, e.g. 440 Hz is A4 + 0 cents."""
    midi = 69.0 + 12.0 * math.log2(hz / 440.0)
    nearest = round(midi)
    name = f"{_NOTE_NAMES[nearest % 12]}{nearest // 12 - 1}"
    return Pitch(hz=hz, note=name, cents=100.0 * (midi - nearest), inharmonicity=inharmonicity)


#: The inharmonicity coefficients tried when looking for a note's overtones: 0 (harmonic), and
#: from 1e-6 to 0.1 in steps of 2%. A piano's strings run from about 1e-5 in the low tenor to a
#: few hundredths at the top.
_TRIED_B = np.concatenate([[0.0], np.geomspace(1e-6, 0.1, round(math.log(1e5) / 0.02) + 1)])


def partial_ratio(number: int | NDArray[np.int64], b: float) -> NDArray[np.float64]:
    """How many times its first partial a stiff string's partial `number` sounds at, for the
    inharmonicity coefficient `b`: n sqrt((1 + b n^2) / (1 + b)) (Fletcher 1964)."""
    n = np.asarray(number, dtype=float)
    result: NDArray[np.float64] = n * np.sqrt((1.0 + b * n * n) / (1.0 + b))
    return result


def _overtones(
    fundamental: float, others: Samples, tolerance: float, b: float
) -> tuple[NDArray[np.int64], NDArray[np.int64]]:
    """Which of the frequencies `others` are overtones of `fundamental` on a string of
    inharmonicity `b`: within `tolerance` (a fraction) of where the stiff-string law puts their
    partial. Their indices into `others`, and their partial numbers."""
    # The law solved for n: b n^4 + n^2 - r^2 (1 + b) = 0, for a ratio r to the fundamental.
    squared = (others / fundamental) ** 2 * (1.0 + b)
    if b > 0.0:
        squared = (np.sqrt(1.0 + 4.0 * b * squared) - 1.0) / (2.0 * b)
    exact = np.sqrt(squared)
    # Whichever whole number either side puts the partial nearer.
    below = np.maximum(np.floor(exact), 1).astype(np.int64)
    above = below + 1
    nearer_above = np.abs(fundamental * partial_ratio(above, b) - others) < np.abs(
        fundamental * partial_ratio(below, b) - others
    )
    numbers = np.where(nearer_above, above, below)
    predicted = fundamental * partial_ratio(numbers, b)
    near = (numbers >= 2) & (np.abs(others - predicted) <= tolerance * predicted)
    return np.flatnonzero(near), numbers[near]


def _fit_b(fundamental: float, hz: Samples, numbers: NDArray[np.int64]) -> float | None:
    """The inharmonicity coefficient that best fits the partials `hz`, numbered `numbers`, of a
    note whose first partial is at `fundamental`: (f_n / n)^2 = f0^2 (1 + B n^2) is a straight
    line in n^2, whose slope over its intercept is B. None unless at least two different
    overtones give the line something to fit."""
    if len(np.unique(numbers)) < 2:
        return None
    n = np.concatenate([[1.0], numbers.astype(float)])
    y = (np.concatenate([[fundamental], hz]) / n) ** 2
    slope, intercept = np.polyfit(n * n, y, 1)
    if intercept <= 0.0:
        return None
    return max(float(slope / intercept), 0.0)


def _measure_b(
    fundamental: float, others: Samples, strengths: Samples, fit: float
) -> tuple[float, bool]:
    """The inharmonicity coefficient of the note whose first partial is at `fundamental`: the B
    that puts the most of `others` (each as loud as `strengths`, in dB) within `fit` (a fraction)
    of the stiff-string law, refined by fitting B to those, numbered from the lowest up (see
    `_track_b`). With it, whether it was measured: with fewer than two overtones, it's only the
    least B that puts the one there is on the law, or 0 with none."""
    counts = [len(_overtones(fundamental, others, fit, b)[0]) for b in _TRIED_B]
    b = float(_TRIED_B[int(np.argmax(counts))])  # the first, so the least B, on a tie
    which, _ = _overtones(fundamental, others, fit, b)
    if len(which) < 2:
        return b, False
    return _track_b(fundamental, others[which], strengths[which], fit, b), True


def _track_b(
    fundamental: float, overtones: Samples, strengths: Samples, fit: float, b: float
) -> float:
    """B refitted to `overtones` (on the law within `fit` for the first guess `b`), numbering them
    from the lowest up, each by the B fitted to those below it. High up, a
    smaller B with every partial numbered one higher can put them all within `fit` too (A0's 53rd
    partial and its 54th at three-quarters of the B are 0.2% apart), so numbering them all by a
    first guess can settle on the wrong B. Low down, where the law can't be mistaken, they fix it
    first. Where two take the same number, the stronger is the partial (`strengths`, in dB): a
    loud string's phantom partials sit near its own, at the sums of two, but far weaker."""
    numbered: dict[int, tuple[float, float]] = {}
    order = np.argsort(overtones)
    for hz, db in zip(overtones[order], strengths[order], strict=True):
        which, numbers = _overtones(fundamental, np.array([hz]), fit, b)
        if len(which) == 0:
            continue
        number = int(numbers[0])
        if number in numbered and numbered[number][1] >= db:
            continue
        numbered[number] = (float(hz), float(db))
        if len(numbered) >= 2:
            refined = _fit_b(
                fundamental,
                np.array([h for h, _ in numbered.values()]),
                np.array(list(numbered), dtype=np.int64),
            )
            if refined is not None:
                b = refined
    return b


#: A pitch is named only when its first, second or third partial is within this of the strongest of
#: all: fainter, it's a resonance ringing under the notes (the board's lowest modes, step 6.5),
#: whose "overtones" are partials of the notes that happen to lie near its multiples.
NAMED_DB = 20.0


def pitches(
    found: list[Partial], range_db: float = 40.0, tolerance: float = 0.03, fit: float = 0.01
) -> list[Pitch]:
    """The pitches among `found` partials, lowest first, each with its inharmonicity.

    The lowest strong partial (within `range_db` of the strongest) is a pitch. Its inharmonicity
    coefficient B is measured from the partials within `fit` (a fraction) of where a stiff
    string's would be (see `_measure_b`), and its overtones are the partials within `tolerance`
    of where the law puts them for that B, so a harmonic note's are near whole multiples. B is
    reported when at least two overtones fit it; a note with one overtone (the top keys) still
    takes it as its own. A pitch whose first three partials are all more than `NAMED_DB`
    under the strongest is a resonance, not named, and takes no overtones. The lowest strong
    partial left is the next pitch, and so on. A note an octave or a twelfth above another is
    heard as its overtone, as a quick listen would.
    """
    if not found:
        return []
    loudest = max(p.db for p in found)
    strong = sorted((p.hz, p.db) for p in found if p.db >= loudest - range_db)
    unexplained = np.array([hz for hz, _ in strong])
    strengths = np.array([db for _, db in strong])
    result: list[Pitch] = []
    while len(unexplained) > 0:
        fundamental, others = float(unexplained[0]), unexplained[1:]
        b, measured = _measure_b(fundamental, others, strengths[1:], fit)
        which, numbers = _overtones(fundamental, others, tolerance, b)
        lowest = np.append(strengths[1:][which][numbers <= 3], strengths[0])
        if float(lowest.max()) >= loudest - NAMED_DB:
            result.append(name_pitch(fundamental, b if measured else None))
            unexplained = np.delete(others, which)
            strengths = np.delete(strengths[1:], which)
        else:
            # A resonance explains nothing above it: a faint board mode under a note mustn't
            # take the note's partials as its own overtones.
            unexplained = others
            strengths = strengths[1:]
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


#: The slowest fall, in dB/s, a decay stage tells from a held sound: a T60 of 600 s. Anything
#: slower has no T60.
STEADY_DB_PER_S = 0.1


def _stage(times: Samples, db: Samples) -> DecayStage:
    slope, intercept, _ = _line(times, db)
    falling = slope < -STEADY_DB_PER_S
    return DecayStage(
        start=float(times[0]),
        end=float(times[-1]),
        start_db=slope * float(times[0]) + intercept,
        db_per_s=slope,
        t60=-60.0 / slope if falling else None,
    )


def decay(
    curve: Level,
    start: float,
    end: float,
    range_db: float = 70.0,
    min_stage: float = 0.05,
    *,
    max_stages: int = 3,
) -> list[DecayStage]:
    """How the sound between `start` and `end` seconds dies away: in straight-line stages, up to
    `max_stages`, one more each time the level clearly bends (a piano's double decay, its first
    fall and its aftersound, then its release after the damper). Measured from the loudest point
    down to `range_db` below it or the floor.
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

    pieces = [(0, len(times))]
    # Split the stretch whose split helps most, while one clearly does: a held note's double
    # decay (its first fall and its aftersound), then its release.
    while len(pieces) < max_stages:
        best: tuple[float, int, int] | None = None
        for which, (lo, hi) in enumerate(pieces):
            split = _best_split(times[lo:hi], db[lo:hi], shortest)
            if split is not None and (best is None or split[0] > best[0]):
                best = (split[0], which, lo + split[1])
        if best is None:
            break
        _, which, at = best
        lo, hi = pieces[which]
        pieces[which : which + 1] = [(lo, at), (at, hi)]
    return [_stage(times[lo:hi], db[lo:hi]) for lo, hi in pieces]


def _best_split(times: Samples, db: Samples, shortest: int) -> tuple[float, int] | None:
    """Where two straight lines fit the stretch far better than one, and by how much (the squared
    error saved), or None. Two only when one line clearly doesn't fit (over 0.5 dB rms) and two do
    far better."""
    splits = np.arange(shortest, len(times) - shortest + 1)
    if len(splits) == 0:
        return None
    _, _, one_line = _line(times, db)
    two_lines = _split_errors(times, db, splits)
    best = int(np.argmin(two_lines))
    if two_lines[best] < 0.25 * one_line and one_line > len(times) * 0.5**2:
        return float(one_line - two_lines[best]), int(splits[best])
    return None


def stage_line(stages: list[DecayStage], times: Samples) -> Samples:
    """The level `stages`' lines give at each of `times`: the line of the stage it falls in, or
    the nearest stage's before the first and after the last."""
    starts = np.array([stage.start for stage in stages])
    which = np.clip(np.searchsorted(starts, times, side="right") - 1, 0, len(stages) - 1)
    start = starts[which]
    start_db = np.array([stage.start_db for stage in stages])[which]
    slope = np.array([stage.db_per_s for stage in stages])[which]
    result: Samples = start_db + slope * (times - start)
    return result


#: The slowest and fastest beats measured, in hertz: the level curves can't follow one much
#: faster, and a slower one is lost in the decay.
SLOWEST_BEAT = 0.2
FASTEST_BEAT = 12.0
#: How far the level must rise and fall about its decay to count as beating, in dB rms.
BEAT_DEPTH_DB = 1.0


def beats(curve: Level, stages: list[DecayStage]) -> float | None:
    """How often a level that decays as `stages` say rises and falls about that decay, in hertz:
    the beats of a partial whose strings are tuned a little apart, its strongest fluctuation in
    the spectrum of what the stages' lines leave. None when it doesn't beat, or too slowly to
    measure: it must swing by `BEAT_DEPTH_DB` rms and fit a cycle and a half in."""
    if not stages:
        return None
    inside = (curve.times >= stages[0].start) & (curve.times <= stages[-1].end)
    times, db = curve.times[inside], curve.db[inside]
    if len(times) < 16:
        return None
    left = db - stage_line(stages, times)
    if float(np.sqrt(np.mean(left**2))) < BEAT_DEPTH_DB:
        return None
    step = float(np.median(np.diff(times)))
    span = float(times[-1] - times[0])
    size = 8 << max(0, math.ceil(math.log2(len(left))))
    spectrum = np.abs(np.fft.rfft((left - left.mean()) * hann(len(left), sym=False), size))
    hz = np.fft.rfftfreq(size, step)
    usable = (hz >= max(SLOWEST_BEAT, 1.5 / span)) & (hz <= FASTEST_BEAT)
    if not usable.any():
        return None
    return float(hz[usable][int(np.argmax(spectrum[usable]))])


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
