"""The attack measurements and the constant-Q spectrogram, checked on synthetic sounds whose
answers are known."""

import itertools
import math

import numpy as np
import pytest

from pianolab_analysis.attack import SHORTEST_RISE_WINDOW, brightness, rise_time
from pianolab_analysis.audio import Audio, Samples
from pianolab_analysis.spectrogram import constant_q

RATE = 48_000
#: A0, middle C and C7: the bottom, middle and top of the keyboard.
KEYS = [27.5, 261.626, 2093.0]


def harmonics(fundamental: float, levels: list[float], seconds: float, start: float) -> Samples:
    """Harmonic partials of `fundamental` at amplitudes `levels`, from `start` seconds, steady."""
    t = np.arange(round(seconds * RATE)) / RATE - start
    sound = sum(
        level * np.sin(2 * np.pi * fundamental * (n + 1) * t) for n, level in enumerate(levels)
    )
    result: Samples = np.where(t >= 0, sound, 0.0)
    return result


def ramp(seconds: float, start: float, rise: float) -> Samples:
    """An envelope rising in a straight line from 0 at `start` to 1, `rise` seconds later: its
    10% to 90% rise time is 0.8 `rise`."""
    t = np.arange(round(seconds * RATE)) / RATE - start
    result: Samples = np.clip(t / rise, 0.0, 1.0)
    return result


def audio(samples: Samples) -> Audio:
    return Audio(samples=samples, rate=RATE)


class TestRiseTime:
    @pytest.mark.parametrize("fundamental", KEYS)
    def test_a_slow_rise_is_measured(self, fundamental: float) -> None:
        # Long compared with a period (A0's is 36 ms), as the window is a period long.
        rise = 0.3
        sound = harmonics(fundamental, [0.5, 0.2], 2.0, 0.5) * ramp(2.0, 0.5, rise)
        measured = rise_time(audio(sound), 0.5, 2.0, fundamental)
        assert measured == pytest.approx(0.8 * rise, rel=0.03)

    @pytest.mark.parametrize("fundamental", KEYS[1:])
    def test_a_quick_rise_is_measured_to_within_its_window(self, fundamental: float) -> None:
        rise = 0.02
        sound = harmonics(fundamental, [0.5], 1.0, 0.3) * ramp(1.0, 0.3, rise)
        measured = rise_time(audio(sound), 0.3, 1.0, fundamental)
        window = math.ceil(SHORTEST_RISE_WINDOW * fundamental) / fundamental
        assert measured == pytest.approx(0.8 * rise, abs=0.25 * window)

    def test_a_ringing_note_before_it_is_taken_away(self) -> None:
        # An octave above, so its partial is whole periods of the new note too.
        ringing = harmonics(523.25, [0.5], 2.0, 0.0)
        new = harmonics(261.626, [0.3], 2.0, 1.0) * ramp(2.0, 1.0, 0.1)
        measured = rise_time(audio(ringing + new), 1.0, 2.0, 261.626)
        # Their cross term only cancels over a period while the new note holds still, so the
        # quiet start of the rise is a little off.
        assert measured == pytest.approx(0.08, rel=0.1)

    def test_silence_has_none(self) -> None:
        assert rise_time(audio(np.zeros(RATE)), 0.5, 1.0, 440.0) is None


class TestBrightness:
    @pytest.mark.parametrize("fundamental", KEYS)
    def test_the_centroid_counts_the_partials_by_power(self, fundamental: float) -> None:
        levels = [0.5, 0.25, 0.1, 0.05]
        levels = levels[: max(1, min(len(levels), int(20_000 / fundamental)))]
        sound = harmonics(fundamental, levels, 1.5, 0.3)
        expected = sum((n + 1) * a * a for n, a in enumerate(levels)) / sum(a * a for a in levels)
        values = brightness(audio(sound), 0.3, 1.5, fundamental)
        assert len(values) == 11
        assert values[0][0] == 0.0
        assert values[-1][0] == pytest.approx(0.1)
        for _, value in values:
            assert value == pytest.approx(expected, rel=0.03)

    def test_it_falls_as_the_high_partials_die(self) -> None:
        t = np.arange(RATE) / RATE - 0.2
        fundamental = 261.626
        sound = 0.5 * np.sin(2 * np.pi * fundamental * t) + 0.5 * np.exp(-t / 0.02) * np.sin(
            2 * np.pi * 8 * fundamental * t
        )
        sound = np.where(t >= 0, sound, 0.0)
        values = [value for _, value in brightness(audio(sound), 0.2, 1.0, fundamental)]
        assert values[0] > 3.0
        assert values[-1] < 1.2
        assert all(later < earlier for earlier, later in itertools.pairwise(values))

    def test_a_short_note_stops_early(self) -> None:
        sound = harmonics(440.0, [0.5], 1.0, 0.3)
        # Four periods of A4 are 9 ms: windows from 0 to 40 ms after the onset fit in 50 ms.
        assert len(brightness(audio(sound), 0.3, 0.35, 440.0)) == 5


class TestConstantQ:
    def test_rows_are_log_spaced_from_20_hz(self) -> None:
        _, freqs, _ = constant_q(audio(np.zeros(RATE)))
        assert freqs[0] == pytest.approx(20.0)
        assert freqs[-1] <= 20_000.0
        assert np.allclose(np.diff(np.log2(freqs)), 1 / 48)

    def test_an_onset_in_the_treble_is_sharp(self) -> None:
        sound = harmonics(4186.0, [0.5], 1.0, 0.5)
        times, freqs, db = constant_q(audio(sound))
        row = int(np.argmin(np.abs(freqs - 4186.0)))
        loud = times[db[:, row] > db[:, row].max() - 20.0]
        # Its window is about 5 ms long, so it shows no more than that early.
        assert loud[0] == pytest.approx(0.5, abs=0.006)

    def test_a0s_low_partials_stay_apart(self) -> None:
        sound = harmonics(27.5, [0.5, 0.5, 0.5, 0.5], 3.0, 0.0)
        times, freqs, db = constant_q(audio(sound))
        middle = db[np.argmin(np.abs(times - 1.5))]

        def at(hz: float) -> float:
            return float(middle[int(np.argmin(np.abs(freqs - hz)))])

        for n in range(1, 4):
            between = at(27.5 * (n + 0.5))
            assert at(27.5 * n) > between + 20.0
            assert at(27.5 * (n + 1)) > between + 20.0

    def test_a_sine_reads_its_level(self) -> None:
        sound = 0.5 * np.sin(2 * np.pi * 1000.0 * np.arange(RATE) / RATE)
        times, _, db = constant_q(audio(sound))
        middle = db[np.argmin(np.abs(times - 0.5))]
        assert float(middle.max()) == pytest.approx(20 * math.log10(0.5), abs=0.5)


def test_brightness_keeps_every_window_whatever_the_onset() -> None:
    # Onsets between samples, where rounding each window's ends apart could lose a sample.
    sound = harmonics(440.0, [0.5, 0.2], 1.5, 0.3)
    for offset in np.linspace(0.0, 1.0 / RATE, 7):
        assert len(brightness(audio(sound), 0.3 + offset, 1.5, 440.0)) == 11
