"""The references' catalogue, the AIFF reader and the comparison's ranges, without the network."""

import math
import struct
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.audio import read_aiff, read_audio
from pianolab_analysis.compare import (
    MARGIN_DB,
    Check,
    Measures,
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
