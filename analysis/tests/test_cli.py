"""`piano-lab-analyze`: the measurements as JSON, and the spectrogram."""

import json
from pathlib import Path

import numpy as np
import pytest
from scipy.io import wavfile

from pianolab_analysis.cli import main, spectrogram_path

from .test_measure import ONSET_MS, RATE, tone


def write(path: Path) -> Path:
    note = tone([(110 * n, 0.2 / n) for n in range(1, 6)], seconds=3, start=0.2, t60=6.0)
    chord = tone([(440, 0.1), (554.37, 0.1), (659.25, 0.1)], seconds=3, start=1.5, t60=2.0)
    wavfile.write(path, RATE, (note + chord).astype(np.float32))
    return path


def test_prints_each_note_and_draws_the_spectrogram(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    wav = write(tmp_path / "piece.wav")
    assert main([str(wav)]) == 0
    result = json.loads(capsys.readouterr().out)
    assert result["sampleRate"] == RATE
    assert [n["onset"] for n in result["notes"]] == [
        pytest.approx(0.2, abs=ONSET_MS),
        pytest.approx(1.5, abs=ONSET_MS),
    ]
    assert [[p["note"] for p in n["pitches"]] for n in result["notes"]] == [
        ["A2"],
        ["A4", "C#5", "E5"],
    ]
    assert result["notes"][0]["decay"][0]["t60"] == pytest.approx(6.0, rel=0.05)
    assert result["notes"][0]["partials"][0]["hz"] == pytest.approx(110, abs=0.01)
    picture = spectrogram_path(wav)
    assert result["spectrogram"] == str(picture)
    assert picture.read_bytes().startswith(b"\x89PNG")


def test_can_skip_or_place_the_spectrogram(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    wav = write(tmp_path / "piece.wav")
    assert main([str(wav), "--no-spectrogram"]) == 0
    assert "spectrogram" not in json.loads(capsys.readouterr().out)
    assert not spectrogram_path(wav).exists()
    elsewhere = tmp_path / "out.png"
    assert main([str(wav), "--spectrogram", str(elsewhere)]) == 0
    assert elsewhere.exists()


def test_silence_has_no_notes(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    wav = tmp_path / "silence.wav"
    wavfile.write(wav, RATE, np.zeros(RATE, dtype=np.float32))
    assert main([str(wav)]) == 0
    result = json.loads(capsys.readouterr().out)
    assert result["notes"] == []
    assert result["samplePeakDb"] is None


def test_a_file_it_cant_read_is_an_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    missing = tmp_path / "missing.wav"
    assert main([str(missing)]) == 1
    assert "can't read" in capsys.readouterr().err
    (tmp_path / "text.wav").write_text("not a wav")
    assert main([str(tmp_path / "text.wav")]) == 1
