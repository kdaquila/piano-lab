"""Measuring a note's knock (step 6.5): the sound of its first moments that isn't its partials,
the board's answer to the strike's shove. Levels follow measure.py: a full-scale sine is 0 dB."""

import math
from dataclasses import dataclass

import numpy as np
from scipy.signal.windows import hann

from .audio import Audio, Samples
from .measure import FLOOR_DB

#: The knock is measured over this long from the strike.
KNOCK_SPAN = 0.03
#: The strike is looked for from this long before the onset, which may be up to 5 ms late.
LOOK_BACK = 0.01
#: The strike is the first sample to reach this fraction of the loudest around the onset.
STRIKE_FRACTION = 0.1
#: At most this many partials are taken out, the loudest: few enough that fitting them can't
#: take the knock with them.
MOST_FITTED = 40


@dataclass(frozen=True)
class Knock:
    """What of a note's first moments isn't its partials.

    `db` is its level over `KNOCK_SPAN` from the strike, as a sine of the same power would read;
    `centroid_hz` its colour, the spectral centroid in hertz (None when there's nothing).

    Each partial is taken out as a sinusoid at its measured frequency whose amplitude may grow or
    fade along a parabola over the span, so a partial's own rise and fall is left out as well,
    even one falling 60 dB in a tenth of a second.
    What's left is the knock, and anything else between the partials: for a note struck over
    others, partials still ringing are taken out too, and only the loudest `MOST_FITTED` in all.
    Between partials closer than the span can tell apart (about 33 Hz: the bass), the fit takes
    some of the knock with them.
    """

    db: float
    centroid_hz: float | None


def measure_knock(audio: Audio, onset: float, end: float, partials_hz: list[float]) -> Knock:
    """The knock of the note from `onset` to `end` seconds, whose partials (with any still ringing
    from before, loudest first) are at `partials_hz`."""
    first = max(0, round((onset - LOOK_BACK) * audio.rate))
    last = min(len(audio.samples), round(min(end, onset + KNOCK_SPAN) * audio.rate))
    around = audio.samples[first:last]
    if len(around) == 0 or not np.any(around):
        return Knock(db=FLOOR_DB, centroid_hz=None)
    strike = first + int(np.argmax(np.abs(around) >= STRIKE_FRACTION * np.abs(around).max()))
    stop = min(len(audio.samples), round(min(end, strike / audio.rate + KNOCK_SPAN) * audio.rate))
    piece = audio.samples[strike:stop]
    if len(piece) < 16:
        return Knock(db=FLOOR_DB, centroid_hz=None)
    left = piece - _partials_in(piece, audio.rate, partials_hz)
    power = 2.0 * float(np.mean(left**2))
    db = max(FLOOR_DB, 10.0 * math.log10(power)) if power > 0.0 else FLOOR_DB
    return Knock(db=db, centroid_hz=_centroid(left, audio.rate))


def _partials_in(piece: Samples, rate: int, partials_hz: list[float]) -> Samples:
    """The best fit to `piece` of sinusoids at `partials_hz` (each with an amplitude that changes
    along a parabola), by least squares."""
    t = np.arange(len(piece)) / rate
    columns = []
    for hz in partials_hz[:MOST_FITTED]:
        if 0.0 < hz < rate / 2.0:
            cos = np.cos(2.0 * np.pi * hz * t)
            sin = np.sin(2.0 * np.pi * hz * t)
            columns += [cos, sin, t * cos, t * sin, t * t * cos, t * t * sin]
    if not columns:
        return np.zeros_like(piece)
    basis = np.stack(columns, axis=1)
    coefficients, *_ = np.linalg.lstsq(basis, piece, rcond=None)
    fitted: Samples = basis @ coefficients
    return fitted


def _centroid(samples: Samples, rate: int) -> float | None:
    """The spectral centroid of `samples` in hertz, through a Hann window; None for silence."""
    size = 4 << max(0, math.ceil(math.log2(len(samples))))
    spectrum = np.abs(np.fft.rfft(samples * hann(len(samples), sym=False), size)) ** 2
    total = float(spectrum.sum())
    if total <= 0.0:
        return None
    hz = np.fft.rfftfreq(size, 1.0 / rate)
    return float((hz * spectrum).sum() / total)
