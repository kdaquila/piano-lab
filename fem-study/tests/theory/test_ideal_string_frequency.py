import pytest

from fem_study.strings.middle_c import LENGTH_M
from fem_study.theory.ideal_string_frequency import ideal_string_frequency
from tests.theory.middle_c_chain import middle_c_wave_speed

# Middle C's f0 as Chabassier and Duruflé list it (RT-0425, appendix A, C4).
# The report tunes to A4 = 441 Hz, hence 262.22 Hz rather than 261.63 Hz.
PAPER_FREQUENCY_HZ = 262.22

# How far apart our f0 and the paper's may be. The paper rounds the tension to 741 N, and
# ±0.5 N of rounding alone moves f0 by ±0.09 Hz, so ask for agreement within 0.1 Hz.
ROUNDING_TOLERANCE_HZ = 0.1


def test_middle_c_derives_the_papers_frequency() -> None:
    """The f0 derived from the paper's tension, wire and length matches the f0 it lists."""
    frequency_hz = ideal_string_frequency(middle_c_wave_speed(), LENGTH_M)

    assert frequency_hz == pytest.approx(PAPER_FREQUENCY_HZ, abs=ROUNDING_TOLERANCE_HZ)


def test_halving_the_length_doubles_the_frequency() -> None:
    """f0 grows as 1/L: half the speaking length sounds an octave higher."""
    c = middle_c_wave_speed()

    long_hz = ideal_string_frequency(c, LENGTH_M)
    short_hz = ideal_string_frequency(c, LENGTH_M / 2)

    assert short_hz == pytest.approx(2 * long_hz)
