import pytest

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3
from fem_study.strings.middle_c import DIAMETER_M
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.linear_density import linear_density


def test_middle_c_wire_has_the_hand_calculated_area() -> None:
    """Middle C's wire: π · (1.006 mm)² / 4 ≈ 7.9485e-7 m²."""
    assert cross_section_area(DIAMETER_M) == pytest.approx(7.9485e-7, rel=1e-4)


def test_middle_c_wire_weighs_about_6_24_grams_per_metre() -> None:
    """Middle C's wire matches the hand calculation: 7850 · π · (1.006 mm)² / 4 ≈ 6.2396 g/m."""
    mu = linear_density(DENSITY_KG_PER_M3, cross_section_area(DIAMETER_M))

    assert mu == pytest.approx(6.2396e-3, rel=1e-4)
