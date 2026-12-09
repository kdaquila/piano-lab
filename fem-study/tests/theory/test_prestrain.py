import pytest

from fem_study.materials.piano_wire import YOUNG_MODULUS_PA
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.prestrain import prestrain


def test_middle_c_is_stretched_about_046_percent() -> None:
    """741 N / (2.02e11 Pa · 7.948e-7 m²) ≈ 0.4615%."""
    strain = prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))

    assert strain == pytest.approx(4.615e-3, rel=1e-3)
