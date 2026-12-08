import pytest

from fem_study.strings.middle_c import TENSION_N
from fem_study.theory.wave_speed import wave_speed
from tests.theory.middle_c_chain import middle_c_linear_density


def test_middle_c_waves_run_at_about_345_metres_per_second() -> None:
    """Middle C matches the hand calculation: √(741 N / 6.2396 g/m) ≈ 344.6 m/s."""
    assert wave_speed(TENSION_N, middle_c_linear_density()) == pytest.approx(344.6, rel=1e-3)


def test_quadrupling_the_tension_doubles_the_speed() -> None:
    """The wave speed grows as √T: four times the tension makes waves run twice as fast."""
    mu = middle_c_linear_density()

    assert wave_speed(4 * TENSION_N, mu) == pytest.approx(2 * wave_speed(TENSION_N, mu))
