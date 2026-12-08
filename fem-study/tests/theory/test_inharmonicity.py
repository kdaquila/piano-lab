import pytest

from fem_study.strings.middle_c import LENGTH_M, TENSION_N
from fem_study.theory.inharmonicity import inharmonicity
from tests.theory.middle_c_chain import middle_c_bending_stiffness


def test_middle_c_has_the_hand_calculated_bending_stiffness() -> None:
    """Middle C: 2.02e11 Pa · 5.0276e-14 m⁴ ≈ 0.010156 N·m²."""
    assert middle_c_bending_stiffness() == pytest.approx(0.010156, rel=1e-4)


def test_middle_c_matches_the_hand_calculation() -> None:
    """Middle C: π² · 0.010156 N·m² / (741 N · (0.657 m)²) ≈ 3.134e-4."""
    b = inharmonicity(middle_c_bending_stiffness(), TENSION_N, LENGTH_M)

    assert b == pytest.approx(3.134e-4, rel=1e-3)


def test_doubling_the_tension_halves_the_inharmonicity() -> None:
    """B falls as 1/T: tension pulls harder against the wire's stiffness."""
    ei = middle_c_bending_stiffness()

    loose = inharmonicity(ei, TENSION_N, LENGTH_M)
    tight = inharmonicity(ei, 2 * TENSION_N, LENGTH_M)

    assert tight == pytest.approx(loose / 2)
