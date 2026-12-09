"""The references' catalogue, the AIFF reader and the comparison's ranges, without the network."""

import math
import struct
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.audio import Audio, read_aiff, read_audio
from pianolab_analysis.compare import (
    MARGIN_DB,
    Check,
    Measures,
    _rate,
    breakdown,
    checks,
    level_checks,
    losses_of_ours,
)
from pianolab_analysis.references import (
    COMPARED,
    NOTES,
    catalogue,
    default_cache,
    find,
    note_name,
)

from .piano import available


def test_every_minor_third_from_a0_to_c8() -> None:
    assert NOTES[0] == 21
    assert NOTES[-1] == 108
    assert set(COMPARED) <= set(NOTES)


def test_names_follow_each_source() -> None:
    assert note_name(63) == "D#4"
    assert note_name(63, flats=True) == "Eb4"
    iowa = find(63, "mf", "iowa")
    bar = find(63, "ff", "pianobar")
    assert iowa is not None and iowa.url.endswith("/Piano.mf.Eb4.aiff")
    assert bar is not None and bar.url.endswith("/D%234v14.wav")
    assert bar.file == "bitklavier-pianobar/D#4v14.wav"


def test_iowa_has_no_soft_a0() -> None:
    assert find(21, "pp", "iowa") is None
    assert find(21, "ff", "iowa") is not None


def test_the_binaural_head_only_for_the_compared_notes() -> None:
    heads = [r for r in catalogue() if r.source == "binaural"]
    assert {r.midi for r in heads} == set(COMPARED)
    assert {r.loudness for r in heads} == {"mf", "ff"}


def test_the_cache_sits_beside_the_repository(tmp_path: Path) -> None:
    repo = tmp_path / "repo"
    (repo / ".git").mkdir(parents=True)
    (repo / "analysis").mkdir()
    assert default_cache(repo / "analysis") == tmp_path / "piano-lab-references"


def _extended(value: float) -> bytes:
    """`value` (positive, whole) as an 80-bit extended float."""
    exponent = math.floor(math.log2(value))
    mantissa = round(value * 2.0 ** (63 - exponent))
    return struct.pack(">HQ", exponent + 16383, mantissa)


def _aiff(samples: np.ndarray, rate: int) -> bytes:
    frames, channels = samples.shape
    pcm = (samples * 32768).astype(">i2").tobytes()
    comm = struct.pack(">hIh", channels, frames, 16) + _extended(rate)
    ssnd = struct.pack(">II", 0, 0) + pcm
    chunks = b"COMM" + struct.pack(">I", len(comm)) + comm
    chunks += b"SSND" + struct.pack(">I", len(ssnd)) + ssnd
    return b"FORM" + struct.pack(">I", 4 + len(chunks)) + b"AIFF" + chunks


def test_an_aiff_file_reads_as_a_wav_would(tmp_path: Path) -> None:
    left = np.array([0.0, 0.5, -0.5, -1.0])
    right = np.array([0.25, 0.0, 0.0, 0.5])
    path = tmp_path / "two.aiff"
    path.write_bytes(_aiff(np.stack([left, right], axis=1), 44100))
    audio = read_audio(path)
    assert audio.rate == 44100
    assert audio.left is not None and audio.right is not None
    np.testing.assert_allclose(audio.left, left)
    np.testing.assert_allclose(audio.right, right)
    np.testing.assert_allclose(audio.samples, (left + right) / 2)


def test_not_an_aiff_file(tmp_path: Path) -> None:
    path = tmp_path / "no.aiff"
    path.write_bytes(b"RIFF....WAVE")
    with pytest.raises(ValueError, match="not an AIFF"):
        read_aiff(path)


def test_ours_is_judged_against_the_spread_widened_by_the_margin() -> None:
    b = Measures(hz=262.0, balance={2: -10.0})
    d = Measures(hz=262.0, balance={2: -4.0})
    inside = checks(
        60, "mf", Measures(hz=262.0, balance={2: -4.0 + MARGIN_DB}), {"iowa": b, "pianobar": d}
    )
    outside = checks(60, "mf", Measures(hz=262.0, balance={2: -14.0}), {"iowa": b, "pianobar": d})
    assert [c.within for c in inside] == [True]
    assert [c.within for c in outside] == [False]
    assert outside[0].low == pytest.approx(-10.0 - MARGIN_DB)


def test_the_breakdown_sets_each_partials_losses_beside_its_measured_decay() -> None:
    partial = {"number": 2, "hz": 880.4, "air": 1.2, "steel": 0.3, "heat": 0.0, "bridge": 2.8}
    table: list[dict[str, object]] = [
        {"note": 69, "partials": [partial | {"struck": 9.8}]},
        {"note": 70, "partials": []},
    ]
    found = [
        Check(69, "mf", "decay 2", -12.5, {"iowa": -10.25, "pianobar": -17.5}, -22.0, -9.0),
        Check(69, "ff", "decay 2", -30.0, {"iowa": -30.0}, -40.0, -20.0),
    ]
    report = breakdown(table, found)
    assert report.splitlines()[0] == "## Where each partial's energy goes (mf)"
    rows = [line for line in report.splitlines() if line.startswith("| A4")]
    assert rows == ["| A4 | 2 | 880 | 1.2 | 0.3 | 0.0 | 2.8 | 9.8 | 12.5 | 10.2 | 17.5 |"]


def test_piano_lab_takes_every_keys_partials_losses_apart(tmp_path: Path) -> None:
    if not available():
        pytest.skip("piano-lab isn't built here: run through `npm run test:analysis`")
    table = losses_of_ours(tmp_path)
    assert [key["note"] for key in table] == list(range(21, 109))
    for key in table:
        partials = key["partials"]
        assert isinstance(partials, list)
        assert [p["number"] for p in partials] == list(range(1, 9))
        assert all(p[name] >= 0.0 for p in partials for name in ("air", "steel", "heat"))


def test_each_notes_level_is_judged_against_middle_c_at_the_same_loudness() -> None:
    def heard(level: float) -> Measures:
        return Measures(hz=100.0, level_db=level)

    measured = {
        (60, "mf"): (heard(-50.0), {"iowa": heard(-40.0), "pianobar": heard(-30.0)}),
        (33, "mf"): (heard(-43.0), {"iowa": heard(-42.0), "pianobar": heard(-27.0)}),
        (33, "ff"): (heard(-40.0), {"iowa": heard(-38.0)}),
    }
    (found,) = level_checks(measured)
    assert (found.midi, found.loudness, found.quantity) == (33, "mf", "level")
    assert found.ours == 7.0
    assert found.references == {"iowa": -2.0, "pianobar": 3.0}
    assert (found.low, found.high) == (-2.0 - MARGIN_DB, 3.0 + MARGIN_DB)
    assert found.within is False


def _unison(
    rate: float, seconds: float, noise: float = 0.0, delay: float = 0.0, turn: float = 0.0
) -> Audio:
    """Three strings 0, +2.1 and -1.4 Hz off 1300 Hz, struck after `delay` seconds and falling
    `rate` dB/s, as a unison's upper partial beats; the second and third start `turn` and
    `2 turn` radians ahead of the first, which moves where the beats fall; over `noise` (rms) if
    given."""
    sample_rate = 48_000
    t = np.arange(round(seconds * sample_rate)) / sample_rate
    after = np.maximum(t - delay, 0.0)
    level = 10.0 ** (rate * after / 20.0) * (t >= delay)
    tone = sum(
        np.sin((2.0 * np.pi * (1300.0 + off) * after) + (k * turn))
        for k, off in enumerate((0.0, 2.1, -1.4))
    )
    hiss = np.random.default_rng(7).normal(0.0, noise, len(t)) if noise > 0.0 else 0.0
    return Audio(samples=0.3 * level * tone + hiss, rate=sample_rate)


def test_a_beating_partials_decay_is_measured_wherever_its_beats_fall() -> None:
    # A unison's beats swing its level by many decibels each second; a fit over the first three
    # seconds of it, smoothed, finds the rate it falls at, wherever its beats fall. (Fitted over
    # its first second unsmoothed, as before step 9.2, the first of these reads -6.7 dB/s.)
    for turn in (0.0, 1.0, 2.0, 3.0, 4.0, 5.0):
        rate = _rate(_unison(-12.0, 4.0, turn=turn), 1300.0, 1300.0, 0.0)
        assert rate == pytest.approx(-12.0, abs=1.0), turn


def test_a_partials_decay_is_fitted_only_while_it_stands_above_the_noise() -> None:
    # Falling 30 dB/s into hiss, it reaches the noise in about two seconds: the fit stops 10 dB
    # above it, so the rate isn't flattened by the hiss.
    audio = _unison(-30.0, 8.0, noise=3e-4, delay=1.0)
    rate = _rate(audio, 1300.0, 1300.0, 1.0)
    assert rate == pytest.approx(-30.0, abs=3.0)
    # Too faint from the start to measure for a second: no rate.
    assert _rate(_unison(-30.0, 8.0, noise=0.1, delay=1.0), 1300.0, 1300.0, 1.0) is None
