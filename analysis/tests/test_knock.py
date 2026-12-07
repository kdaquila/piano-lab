"""The knock measurement, checked on synthetic sounds whose knock is known: partials, with and
without a short low ring under them."""

import math

import numpy as np
import pytest

from pianolab_analysis.audio import Audio, Samples
from pianolab_analysis.knock import KNOCK_SPAN, measure_knock
from pianolab_analysis.measure import FLOOR_DB

RATE = 48_000
STRIKE = 0.2


def note(fundamental: float, count: int, seconds: float = 1.0) -> tuple[Samples, list[float]]:
    """A struck note from `STRIKE` seconds: `count` harmonic partials of `fundamental`, each
    falling as a piano's do, faster the higher; and their frequencies, loudest first."""
    t = np.arange(round(seconds * RATE)) / RATE - STRIKE
    hz = [fundamental * (n + 1) for n in range(count) if fundamental * (n + 1) < RATE / 2]
    sound = sum(
        (0.3 / (n + 1)) * np.exp(-3.0 * (n + 1) * np.maximum(t, 0)) * np.sin(2 * np.pi * f * t)
        for n, f in enumerate(hz)
    )
    result: Samples = np.where(t >= 0, sound, 0.0)
    return result, hz


def ring(hz: float, amplitude: float, decay: float, seconds: float = 1.0) -> Samples:
    """A ring at `hz` from `STRIKE` seconds, starting at `amplitude` and falling `decay` nepers a
    second: a board mode answering the strike."""
    t = np.arange(round(seconds * RATE)) / RATE - STRIKE
    result: Samples = np.where(
        t >= 0, amplitude * np.exp(-decay * np.maximum(t, 0)) * np.sin(2 * np.pi * hz * t), 0.0
    )
    return result


def knock_of(samples: Samples, hz: list[float]) -> tuple[float, float | None]:
    measured = measure_knock(Audio(samples=samples, rate=RATE), STRIKE + 0.003, 1.0, hz)
    return measured.db, measured.centroid_hz


@pytest.mark.parametrize("fundamental", [261.626, 2093.0, 4186.0])
def test_partials_alone_have_no_knock(fundamental: float) -> None:
    sound, hz = note(fundamental, 12)
    db, _ = knock_of(sound, hz)
    assert db < -70.0


@pytest.mark.parametrize("fundamental", [1046.5, 2093.0, 4186.0])
def test_a_low_ring_under_the_partials_is_the_knock(fundamental: float) -> None:
    sound, hz = note(fundamental, 12)
    knock = ring(300.0, 0.01, 60.0)
    db, centroid = knock_of(sound + knock, hz)
    # As a sine of the ring's power over the span from the strike reads.
    t = np.arange(round(KNOCK_SPAN * RATE)) / RATE
    expected = 10 * math.log10(2 * np.mean((0.01 * np.exp(-60.0 * t)) ** 2) / 2)
    assert db == pytest.approx(expected, abs=1.0)
    assert centroid == pytest.approx(300.0, rel=0.1)


def test_its_colour_is_where_it_rings() -> None:
    sound, hz = note(2093.0, 8)
    low = knock_of(sound + ring(150.0, 0.01, 60.0), hz)[1]
    high = knock_of(sound + ring(800.0, 0.01, 60.0), hz)[1]
    assert low is not None and high is not None
    assert low < high


def test_silence_has_none() -> None:
    db, centroid = knock_of(np.zeros(RATE), [])
    assert db == FLOOR_DB
    assert centroid is None
