"""The fitting tool's own pieces (step 7.5): its curves, the settings it writes and its score."""

import math

import pytest

from pianolab_analysis.compare import MARGIN_DB, MARGIN_RATE, Check
from pianolab_analysis.fit import (
    CURVES,
    PARTS,
    Knob,
    check_pair,
    curve_at,
    effects,
    grid_report,
    grid_values,
    knobs,
    score,
    sensitivity_report,
    settings_for,
    shift,
    similarity,
    toml,
)

DEFAULTS: dict[str, object] = {
    "hammer.mass": [[21, 11.0], [60, 8.0], [108, 5.0]],
    "hammer.feltExponent": [[21, 2.3], [108, 3.5]],
}


def test_a_curve_passes_through_its_points_and_runs_on_a_log_scale_between_them() -> None:
    points: list[list[float]] = [[21, 10.0], [108, 1.0]]
    assert curve_at(points, 21) == pytest.approx(10.0)
    assert curve_at(points, 108) == pytest.approx(1.0)
    # Two points make a straight line on a log scale: halfway is the geometric mean.
    assert curve_at(points, 64.5) == pytest.approx(math.sqrt(10.0))
    assert curve_at(points, 10) == pytest.approx(10.0)  # flat beyond its ends


def test_a_fitted_curve_is_its_built_in_one_times_a_smooth_ratio() -> None:
    level = math.log(1.25)
    fitted = settings_for(
        {
            "hammer.mass.level": level,
            "hammer.feltExponent.tilt": 0.2,
            "soundboard.lossFactor": 0.03,
        },
        DEFAULTS,
    )
    mass = fitted["hammer.mass"]
    assert isinstance(mass, list)
    # Every point moves by the same ratio, the built-in points and the compared keys alike.
    assert [p[0] for p in mass] == [21, 33, 45, 57, 60, 69, 81, 93, 108]
    built: list[list[float]] = [[21, 11.0], [60, 8.0], [108, 5.0]]
    for key, value in mass:
        assert value == pytest.approx(curve_at(built, key) * 1.25, rel=1e-3)
    exponent = fitted["hammer.feltExponent"]
    assert isinstance(exponent, list)
    by_key = dict((int(k), v) for k, v in exponent)
    base = [[21, 2.3], [108, 3.5]]
    assert by_key[33] == pytest.approx(curve_at(base, 33) - 0.2, abs=1e-3)  # -1 along
    assert by_key[93] == pytest.approx(curve_at(base, 93) + 0.2, abs=1e-3)  # +1 along
    assert fitted["soundboard.lossFactor"] == 0.03
    assert "[soundboard]\nlossFactor = 0.03\n" in toml(fitted)


def test_no_curve_moves_beyond_its_bounds_at_any_key() -> None:
    far = {f"{name}.{part}": 10.0 for name in CURVES for part in PARTS}
    for name, reach in CURVES.items():
        for key in range(21, 109):
            assert abs(shift(far, name, key)) <= reach + 1e-12


def test_every_knob_starts_within_its_bounds() -> None:
    for knob in knobs():
        if knob.part is not None:
            assert knob.low <= 0.0 <= knob.high, knob.label
        assert knob.step > 0.0


def test_the_score_counts_margins_outside_the_spread() -> None:
    def level(ours: float | None) -> Check:
        return Check(33, "mf", "level", ours, {"iowa": 0.0}, -MARGIN_DB, MARGIN_DB)

    assert score([level(0.0), level(MARGIN_DB)]) == 0.0
    assert score([level(2 * MARGIN_DB)]) == pytest.approx(1.0)
    assert score([level(-3 * MARGIN_DB)]) == pytest.approx(2.0)
    assert score([level(None)]) == pytest.approx(2.0)  # ours can't be measured


def test_a_knobs_effect_is_how_far_each_measurement_moves_in_margins() -> None:
    def check(quantity: str, ours: float | None) -> Check:
        return Check(33, "mf", quantity, ours, {}, None, None)

    base = [check("level", 0.0), check("decay 1", -20.0), check("balance 2", 5.0)]
    up = [check("level", 6.0), check("decay 1", -26.0), check("balance 2", None)]
    down = [check("level", 0.0), check("decay 1", -14.0), check("balance 2", 4.0)]
    moved = effects(up, down, base)
    assert moved["33 mf level"] == pytest.approx(6.0 / MARGIN_DB)
    # A decay's margin is a share of the rate, at least 1 dB/s.
    assert moved["33 mf decay 1"] == pytest.approx(-12.0 / max(20.0 * MARGIN_RATE, 1.0))
    assert "33 mf balance 2" not in moved  # one side can't measure it
    # A step cut short by a bound is scaled up to the full span.
    assert effects(up, down, base, 2.0)["33 mf level"] == pytest.approx(12.0 / MARGIN_DB)


def test_a_pair_grid_spans_two_steps_either_side_within_bounds() -> None:
    knob = Knob("soundboard.rimDepth", None, 100.0, 350.0, 40.0)
    assert grid_values(knob, 240.0) == pytest.approx([160.0, 200.0, 240.0, 280.0, 320.0])
    assert grid_values(knob, 120.0)[0] == pytest.approx(100.0)  # held to its bound


def test_a_pair_grid_needs_two_different_knobs_it_knows() -> None:
    check_pair(("hammer.mass.level", "soundboard.rimDepth"))
    with pytest.raises(ValueError, match="no such knob"):
        check_pair(("hammer.mass.levl", "soundboard.rimDepth"))
    with pytest.raises(ValueError, match="two different"):
        check_pair(("hammer.mass.level", "hammer.mass.level"))


def test_a_pair_grid_shows_the_valley_where_one_stands_in_for_the_other() -> None:
    # The best b moves with a, and the score is flat along it: a valley.
    scores = [[1.0, 5.0, 9.0], [5.0, 1.0, 5.0], [9.0, 5.0, 1.0]]
    report = grid_report("a", [0.0, 1.0, 2.0], "b", [0.0, 1.0, 2.0], scores)
    assert "| 0 | 1.0 | 5.0 | 9.0 | 0 |" in report
    assert "| 2 | 9.0 | 5.0 | 1.0 | 2 |" in report
    assert "the score spans 0.0; over the whole grid, 8.0" in report


def test_knobs_that_move_the_same_measurements_alike_are_flagged() -> None:
    x, y = "33 mf level", "33 mf decay 1"
    a = {x: 1.0, y: 2.0}
    assert similarity(a, {x: 2.0, y: 4.0}) == pytest.approx(1.0)
    assert similarity(a, {x: -1.0, y: -2.0}) == pytest.approx(-1.0)
    assert similarity(a, {x: 2.0, y: -1.0}) == pytest.approx(0.0)
    report = sensitivity_report({"a": a, "b": {x: 2.0, y: 4.1}, "c": {x: 2.0, y: -1.0}})
    # By kind: balance, brightness, decay, level, lean (blank where it moves nothing measured).
    assert "| a |  |  | 2.00 | 1.00 |  |" in report
    assert "- a and b: +1.00" in report
    assert "a and c" not in report
