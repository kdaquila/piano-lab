"""Measuring a note's attack: how fast it rises, and how bright it is over its first moments
(step 4.1, for the hammer of milestone 4). Levels follow measure.py: a full-scale sine is 0 dB.
"""

import math
from dataclasses import dataclass

import numpy as np
from scipy.signal.windows import hann

from .audio import Audio, Samples
from .measure import FLOOR_DB

#: The rise is measured up to the note's peak within this long after its onset.
RISE_WITHIN = 0.5
#: The shortest stretch the rise's level is measured over: the fewest whole periods of the note
#: that last this long. Over a single period, a stiff string's partials (not quite whole multiples
#: of it) make the level ripple by a few percent.
SHORTEST_RISE_WINDOW = 0.005
#: The sound before a note is measured this long before its onset, which may be up to 5 ms late.
BEFORE = 0.02
#: Brightness is measured this often after the onset...
BRIGHTNESS_STEP = 0.01
#: ...for this long.
BRIGHTNESS_SPAN = 0.1
#: Brightness is measured over this many of the note's periods.
BRIGHTNESS_PERIODS = 4.0
#: Brightness is measured up to this frequency, the top of hearing (or the Nyquist).
TOP_HZ = 20_000.0


@dataclass(frozen=True)
class Attack:
    """How a note starts.

    `rise` is the time its level takes from 10% to 90% of its peak (as amplitude), or None when it
    can't be told. It's measured over windows of whole periods of the note, at least 5 ms, so a
    rise shorter than about a window reads as about 0.8 of one. A rise slow enough that its onset
    is heard more than `BEFORE` late (over about 100 ms) reads short.

    `brightness` is the spectral centroid as a multiple of the note's fundamental (1 for a pure
    sine; higher is brighter), every `BRIGHTNESS_STEP` seconds from its onset: pairs of (seconds
    after the onset, centroid), each over `BRIGHTNESS_PERIODS` periods. Empty without a pitch.
    Partials still ringing from earlier notes count too, so it's for notes played on their own.
    """

    rise: float | None
    brightness: list[tuple[float, float]]


def measure_attack(audio: Audio, onset: float, end: float, fundamental: float | None) -> Attack:
    """The attack of the note from `onset` to `end` seconds, whose lowest pitch is `fundamental`
    hertz (None if it has none)."""
    return Attack(
        rise=rise_time(audio, onset, end, fundamental),
        brightness=[] if fundamental is None else brightness(audio, onset, end, fundamental),
    )


def _piece(audio: Audio, start: float, end: float) -> tuple[Samples, int]:
    """The samples from `start` to `end` seconds (clipped to the sound), and the first's index."""
    first = max(0, round(start * audio.rate))
    last = min(len(audio.samples), max(first, round(end * audio.rate)))
    return audio.samples[first:last], first


def rise_time(audio: Audio, onset: float, end: float, fundamental: float | None) -> float | None:
    """See `Attack.rise`. The level is the root mean square over a sliding window of whole periods
    (at least `SHORTEST_RISE_WINDOW`), so a steady note's level holds still; the level there was
    before the onset is taken away (as energy), so a note over a ringing one is measured for
    itself."""
    # A whole number of periods, so a steady note's level doesn't ripple.
    period = 1.0 / fundamental if fundamental else SHORTEST_RISE_WINDOW
    window = math.ceil(SHORTEST_RISE_WINDOW / period) * period
    length = max(1, round(window * audio.rate))
    start = onset - BEFORE - window
    piece, first = _piece(audio, start, min(end, onset + RISE_WITHIN))
    if len(piece) < 2 * length:
        return None
    sums = np.concatenate([[0.0], np.cumsum(piece**2)])
    mean_square = (sums[length:] - sums[:-length]) / length
    # mean_square[i] covers the samples i to i + length: centred at i + length / 2.
    times = (first + np.arange(len(mean_square)) + length / 2) / audio.rate
    before = mean_square[times <= onset - BEFORE]
    added = np.maximum(mean_square - (before[-1] if len(before) else 0.0), 0.0)
    amplitude = np.sqrt(2.0 * added)
    after = times >= onset - BEFORE
    times, amplitude = times[after], amplitude[after]
    if len(amplitude) < 2:
        return None
    peak_at = int(np.argmax(amplitude))
    peak = float(amplitude[peak_at])
    if peak <= 10.0 ** (FLOOR_DB / 20.0) * 1e3:
        return None
    rising_times, rising = times[: peak_at + 1], amplitude[: peak_at + 1]

    def crossing(share: float) -> float | None:
        # The last time the level was below `share` of the peak, before reaching the peak.
        below = np.flatnonzero(rising < share * peak)
        if len(below) == 0:
            return None
        i = int(below[-1])
        if i + 1 >= len(rising):
            return None
        a, b = float(rising[i]), float(rising[i + 1])
        fraction = (share * peak - a) / (b - a) if b != a else 0.0
        return float(rising_times[i] + fraction * (rising_times[i + 1] - rising_times[i]))

    low, high = crossing(0.1), crossing(0.9)
    if low is None or high is None:
        return None
    return max(high - low, 0.0)


def _power_spectrum(piece: Samples, rate: int, size: int) -> tuple[Samples, Samples]:
    """The power spectrum of `piece` under a Hann window, zero-padded to `size`: frequencies and
    powers (a full-scale sine's peak is 1)."""
    window = hann(len(piece), sym=False)
    magnitude = np.abs(np.fft.rfft(piece * window, size)) / (window.sum() / 2.0)
    return np.fft.rfftfreq(size, 1.0 / rate), magnitude**2


def brightness(
    audio: Audio, onset: float, end: float, fundamental: float
) -> list[tuple[float, float]]:
    """See `Attack.brightness`. Over four periods, a Hann window's main lobes (2 / length wide
    each side) keep neighbouring harmonics apart, so the centroid is the partials' own."""
    window = BRIGHTNESS_PERIODS / fundamental
    length = max(16, round(window * audio.rate))
    size = 2 << max(0, math.ceil(math.log2(length)))
    freqs = np.fft.rfftfreq(size, 1.0 / audio.rate)
    heard = freqs <= min(TOP_HZ, audio.rate / 2.0)
    result: list[tuple[float, float]] = []
    steps = round(BRIGHTNESS_SPAN / BRIGHTNESS_STEP)
    for step in range(steps + 1):
        at = step * BRIGHTNESS_STEP
        first = round((onset + at) * audio.rate)
        piece = audio.samples[first : first + length]
        if first < 0 or len(piece) < length or onset + at + window > end:
            break
        power = _power_spectrum(piece, audio.rate, size)[1][heard]
        total = float(power.sum())
        if total <= 0.0:
            break
        centroid = float((freqs[heard] * power).sum()) / total
        result.append((round(at, 6), centroid / fundamental))
    return result
