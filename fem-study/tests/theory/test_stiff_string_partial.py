import pytest

from fem_study.strings.middle_c import LENGTH_M, TENSION_N
from fem_study.theory.ideal_string_frequency import ideal_string_frequency
from fem_study.theory.inharmonicity import inharmonicity
from fem_study.theory.partial_stretch_cents import partial_stretch_cents
from fem_study.theory.stiff_string_partial import stiff_string_partial
from tests.theory.middle_c_chain import middle_c_bending_stiffness, middle_c_wave_speed


def middle_c_f0_and_b() -> tuple[float, float]:
    """Middle C's ideal-string frequency f0 (Hz) and inharmonicity B."""
    f0 = ideal_string_frequency(middle_c_wave_speed(), LENGTH_M)
    b = inharmonicity(middle_c_bending_stiffness(), TENSION_N, LENGTH_M)
    return f0, b


@pytest.mark.parametrize(
    ("partial_number", "expected_hz"),
    [(1, 262.30), (2, 524.85), (10, 2663.40), (30, 8908.56)],
)
def test_middle_c_partials_match_the_hand_calculation(
    partial_number: int, expected_hz: float
) -> None:
    """Middle C's partials land where n · f0 · √(1 + B n²) puts them by hand."""
    f0, b = middle_c_f0_and_b()

    assert stiff_string_partial(f0, b, partial_number) == pytest.approx(expected_hz, abs=0.01)


@pytest.mark.parametrize(
    ("partial_number", "expected_cents"),
    [(1, 0.27), (2, 1.08), (10, 26.71), (30, 215.06)],
)
def test_middle_c_partials_stretch_by_the_hand_calculated_cents(
    partial_number: int, expected_cents: float
) -> None:
    """Middle C's partials sit sharp of n · f0 by the amounts in the piece-5 table."""
    _, b = middle_c_f0_and_b()

    assert partial_stretch_cents(b, partial_number) == pytest.approx(expected_cents, abs=0.01)


def test_a_perfectly_flexible_string_is_harmonic() -> None:
    """With B = 0 every partial is exactly n · f0, and none is stretched."""
    for n in range(1, 31):
        assert stiff_string_partial(262.22, 0.0, n) == pytest.approx(n * 262.22)
        assert partial_stretch_cents(0.0, n) == 0.0
