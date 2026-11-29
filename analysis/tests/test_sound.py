"""Sound-quality tests: the real piano-lab, rendered and measured with the same analysis agents
use. How the engine works inside (exact timing, allocation, determinism, clicks, settings) is
tested in C++, next to it."""

import math
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.measure import level

from .piano import Note, available, play

pytestmark = pytest.mark.skipif(
    not available(), reason="plays piano-lab: run through `npm run test:analysis`"
)

A4 = 69


def equal_temperament(midi: int, a4_hz: float = 440.0) -> float:
    return float(a4_hz * 2.0 ** ((midi - A4) / 12.0))


@pytest.mark.parametrize("midi", [21, 60, A4, 108])
def test_every_key_plays_its_own_pitch(midi: int, tmp_path: Path) -> None:
    """A0, middle C, A4 and C8: the extremes and the middle, to a tenth of a cent."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path)
    (note,) = played.report.notes
    (pitch,) = note.pitches
    assert pitch.hz == pytest.approx(equal_temperament(midi), rel=0.1 / 1200 * math.log(2))


def test_the_tuning_reference_moves_every_pitch(tmp_path: Path) -> None:
    played = play([Note(A4, start=0.0, beats=1.5)], tmp_path, "[tuning]\na4Hz = 432\n")
    (note,) = played.report.notes
    assert note.pitches[0].hz == pytest.approx(432.0, abs=0.05)


def test_a_full_strike_is_loud_but_doesnt_clip(tmp_path: Path) -> None:
    """One key at full velocity. (Several together can clip for now: nothing limits the sum.)"""
    played = play([Note(A4, start=0.0, beats=1.0)], tmp_path)
    assert played.report.sample_peak_db < 0.0
    (note,) = played.report.notes
    assert note.peak_db > -20.0


def test_loudness_follows_velocity(tmp_path: Path) -> None:
    """Amplitude is proportional to velocity: a quarter of the velocity is 12 dB quieter."""
    loud = play([Note(A4, start=0.0, beats=1.0, loudness=1.0)], tmp_path / "loud")
    soft = play([Note(A4, start=0.0, beats=1.0, loudness=0.25)], tmp_path / "soft")
    difference = loud.report.notes[0].peak_db - soft.report.notes[0].peak_db
    assert difference == pytest.approx(20 * math.log10(4), abs=0.3)


def test_the_damper_stops_a_note_in_its_release_time(tmp_path: Path) -> None:
    played = play([Note(A4, start=0.0, beats=1.0)], tmp_path, "[sine]\nreleaseT60 = 0.4\n")
    (note,) = played.report.notes
    released = note.decay[-1]
    assert released.start == pytest.approx(1.0, abs=0.06)
    assert released.t60 == pytest.approx(0.4, rel=0.05)
    # The render runs until the piano is silent (below -100 dB): about 1.67 T60 after release.
    assert played.audio.duration == pytest.approx(1.0 + 0.4 * 100 / 60, abs=0.1)
    curve = level(played.audio)
    assert float(np.min(curve.db[curve.times > 1.0])) < -90.0


def test_notes_start_when_they_are_played(tmp_path: Path) -> None:
    notes = [Note(60, start=0.0, beats=0.5), Note(64, start=0.5, beats=0.5), Note(67, 1.25, 0.5)]
    played = play(notes, tmp_path)
    assert [n.onset for n in played.report.notes] == [
        pytest.approx(0.0, abs=0.005),
        pytest.approx(0.5, abs=0.005),
        pytest.approx(1.25, abs=0.005),
    ]
    assert [[p.note for p in n.pitches] for n in played.report.notes] == [["C4"], ["E4"], ["G4"]]
