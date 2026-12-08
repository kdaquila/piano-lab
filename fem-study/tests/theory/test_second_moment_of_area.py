import pytest

from fem_study.strings.middle_c import DIAMETER_M
from fem_study.theory.second_moment_of_area import second_moment_of_area


def test_middle_c_wire_matches_the_hand_calculation() -> None:
    """Middle C's wire: π · (1.006 mm)⁴ / 64 ≈ 5.0276e-14 m⁴."""
    assert second_moment_of_area(DIAMETER_M) == pytest.approx(5.0276e-14, rel=1e-4)


def test_doubling_the_diameter_makes_the_wire_16_times_harder_to_bend() -> None:
    """I grows as d⁴."""
    thin = second_moment_of_area(DIAMETER_M)
    thick = second_moment_of_area(2 * DIAMETER_M)

    assert thick == pytest.approx(16 * thin)
