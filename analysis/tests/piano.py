"""Playing the real piano-lab in tests: write a short score, render it with `piano-lab render`, and
measure it.

The npm tasks that run the tests (`npm run test:analysis`, `npm run check`) build piano-lab first
and say where it is, in `PIANO_LAB_NODE` (the Node program) and `PIANO_LAB_COMMAND`
(`web-server/bin/piano-lab.js`). Without them, the tests that play the piano are skipped.
"""

import os
import subprocess
from dataclasses import dataclass
from pathlib import Path

from pianolab_analysis.audio import Audio, read_wav
from pianolab_analysis.report import Report, analyse

#: MusicXML's `dynamics` for full velocity: 100 is forte, MIDI velocity 90 of 127.
_FULL_DYNAMICS = 100 * 127 / 90

_STEPS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


@dataclass(frozen=True)
class Note:
    """A note to play: its MIDI number, when it starts and how long it's held, in beats, and its
    loudness as a share of full velocity (MusicXML's `dynamics`, where 100 is forte)."""

    midi: int
    start: float
    beats: float
    loudness: float = 1.0


def _pitch(midi: int) -> str:
    octave, step = divmod(midi, 12)
    names = [(name, 0) for name in _STEPS] + [(name, 1) for name in ("C", "D", "F", "G", "A")]
    name, alter = next((n, a) for n, a in names if _STEPS[n] + a == step)
    return (
        f"<pitch><step>{name}</step>"
        + (f"<alter>{alter}</alter>" if alter else "")
        + f"<octave>{octave - 1}</octave></pitch>"
    )


def score(notes: list[Note], tempo: float = 60.0) -> str:
    """A MusicXML score playing `notes` at `tempo` quarter notes a minute (one beat a second by
    default). Each note gets its own voice, so notes can overlap freely."""
    divisions = 480
    end = max(n.start + n.beats for n in notes)
    voices = []
    for number, note in enumerate(notes, start=1):
        parts = []
        if note.start > 0:
            parts.append(
                f"<note><rest/><duration>{round(note.start * divisions)}</duration>"
                f"<voice>{number}</voice></note>"
            )
        parts.append(
            f'<note dynamics="{note.loudness * _FULL_DYNAMICS:.4f}">{_pitch(note.midi)}'
            f"<duration>{round(note.beats * divisions)}</duration><voice>{number}</voice></note>"
        )
        tail = end - note.start - note.beats
        if tail > 0:
            parts.append(
                f"<note><rest/><duration>{round(tail * divisions)}</duration>"
                f"<voice>{number}</voice></note>"
            )
        voices.append("".join(parts))
    back = f"<backup><duration>{round(end * divisions)}</duration></backup>"
    return (
        '<?xml version="1.0" encoding="UTF-8"?>'
        '<score-partwise version="4.0">'
        '<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>'
        '<part id="P1"><measure number="1">'
        f"<attributes><divisions>{divisions}</divisions>"
        "<time><senza-misura/></time></attributes>"
        f"<direction><direction-type><metronome><beat-unit>quarter</beat-unit>"
        f"<per-minute>{tempo}</per-minute></metronome></direction-type>"
        f'<sound tempo="{tempo}"/></direction>'
        + back.join(voices)
        + "</measure></part></score-partwise>"
    )


def available() -> bool:
    """Whether the npm task said where piano-lab is."""
    return "PIANO_LAB_NODE" in os.environ and "PIANO_LAB_COMMAND" in os.environ


@dataclass(frozen=True)
class Played:
    audio: Audio
    report: Report


def play(notes: list[Note], folder: Path, settings: str = "") -> Played:
    """Renders `notes` with piano-lab's built-in settings, plus `settings` (TOML), and measures
    the result. The user's own settings.toml never applies."""
    folder.mkdir(parents=True, exist_ok=True)
    piece = folder / "piece.musicxml"
    piece.write_text(score(notes), encoding="utf-8")
    settings_file = folder / "settings.toml"
    settings_file.write_text(settings, encoding="utf-8")
    wav = folder / "piece.wav"
    command = [
        os.environ["PIANO_LAB_NODE"],
        os.environ["PIANO_LAB_COMMAND"],
        "render",
        str(piece),
        "-o",
        str(wav),
        "--settings",
        str(settings_file),
    ]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    assert result.returncode == 0, result.stderr
    assert "warning" not in result.stderr, result.stderr
    audio = read_wav(wav)
    return Played(audio=audio, report=analyse(audio))
