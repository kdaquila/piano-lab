"""The references' catalogue, the AIFF reader and the comparison's ranges, without the network."""

import math
import struct
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.audio import read_aiff, read_audio
from pianolab_analysis.compare import MARGIN_DB, Measures, checks
from pianolab_analysis.references import (
    COMPARED,
    NOTES,
    catalogue,
    default_cache,
    find,
    note_name,
)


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
