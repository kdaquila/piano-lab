"""Playing the real piano-lab in tests: write a short score, render it with `piano-lab render`, and
measure it.

The npm tasks that run the tests (`npm run test:analysis`, `npm run check`) build piano-lab first
and say where it is, in `PIANO_LAB_NODE` (the Node program) and `PIANO_LAB_COMMAND`
(`web-server/bin/piano-lab.js`). Without them, the tests that play the piano are skipped.
"""

import os
import re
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


@dataclass(frozen=True)
class Pedal:
    """A move of the sustain pedal: when, in beats, and whether it goes down or comes up."""

    at: float
    down: bool


def _pedal_marks(pedal: list[Pedal], end: float, divisions: int) -> str:
    """The pedal moves as `<pedal>` markings, from the start of the measure (the reader's
    position is `end` beats in, after the last voice)."""
    marks = f"<backup><duration>{round(end * divisions)}</duration></backup>"
    position = 0.0
    for move in sorted(pedal, key=lambda m: m.at):
        if move.at > position:
            ticks = round((move.at - position) * divisions)
            marks += f"<forward><duration>{ticks}</duration></forward>"
            position = move.at
        kind = "start" if move.down else "stop"
        marks += f'<direction><direction-type><pedal type="{kind}"/></direction-type></direction>'
    return marks


def score(notes: list[Note], tempo: float = 60.0, pedal: list[Pedal] | None = None) -> str:
    """A MusicXML score playing `notes` at `tempo` quarter notes a minute (one beat a second by
    default), with the sustain `pedal` moves as markings. Each note gets its own voice, so notes
    can overlap freely."""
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
        + _pedal_marks(pedal or [], end, divisions)
        + "</measure></part></score-partwise>"
    )


def _variable_length(value: int) -> bytes:
    """`value` as a MIDI file's variable-length quantity."""
    groups = [value & 0x7F]
    value >>= 7
    while value:
        groups.append((value & 0x7F) | 0x80)
        value >>= 7
    return bytes(reversed(groups))


def midi_file(notes: list[Note], pedal: list[Pedal] | None = None) -> bytes:
    """A Standard MIDI file (type 0) playing `notes` at one beat a second, with the sustain `pedal`
    moves as controller 64 (127 down, 0 up). Velocity is `loudness * 127`."""
    ticks_per_beat = 480
    timed: list[tuple[int, int, bytes]] = []  # (tick, order at that tick, message)
    for note in notes:
        velocity = max(1, round(note.loudness * 127))
        timed.append((round(note.start * ticks_per_beat), 2, bytes([0x90, note.midi, velocity])))
        end = round((note.start + note.beats) * ticks_per_beat)
        timed.append((end, 0, bytes([0x80, note.midi, 0])))
    for move in pedal or []:
        value = 127 if move.down else 0
        timed.append((round(move.at * ticks_per_beat), 1, bytes([0xB0, 64, value])))
    track = b"\x00\xff\x51\x03\x0f\x42\x40"  # tempo: 1,000,000 microseconds a beat
    now = 0
    for tick, _, message in sorted(timed, key=lambda t: (t[0], t[1])):
        track += _variable_length(tick - now) + message
        now = tick
    track += b"\x00\xff\x2f\x00"  # end of track
    header = b"MThd" + (6).to_bytes(4, "big") + bytes([0, 0, 0, 1])
    header += ticks_per_beat.to_bytes(2, "big")
    return header + b"MTrk" + len(track).to_bytes(4, "big") + track


def at_full_scale(settings: str) -> str:
    """`settings` (TOML) played loud (`string.gain` 1.27) unless they set the gain. Heard through
    the board at the player's ears (step 6.5), a quiet level leaves a soft note some 55 dB down,
    where the analysis starts to miss it; the tests measure the physics, not the level, so they
    play where the loudest keys peak at about 1.27 times full scale. Renders are floating point and
    never limited, so nothing clips. (The same sound as gain 2.5 at 15 Pa, from step 7.7, and gain
    1 at 6 Pa before it: full scale is recalibrated to 7.6 Pa by step 9.3.)"""
    if re.search(r"^gain = ", settings, flags=re.MULTILINE):
        return settings
    if settings and not settings.endswith("\n"):
        settings += "\n"
    if "[string]\n" in settings:
        return settings.replace("[string]\n", "[string]\ngain = 1.27\n", 1)
    return settings + "[string]\ngain = 1.27\n"


def one_string(settings: str) -> str:
    """`settings` (TOML) with one string a key, in place of any stringing they set."""
    line = f"strings = [[{LOWEST_KEY}, 1]]\n"
    settings = re.sub(r"^strings = .*\n", "", settings, flags=re.MULTILINE)
    if settings and not settings.endswith("\n"):
        settings += "\n"
    if "[string]\n" in settings:
        return settings.replace("[string]\n", "[string]\n" + line, 1)
    return settings + "[string]\n" + line


#: A0, the lowest key, as a MIDI note.
LOWEST_KEY = 21


def available() -> bool:
    """Whether the npm task said where piano-lab is."""
    return "PIANO_LAB_NODE" in os.environ and "PIANO_LAB_COMMAND" in os.environ


@dataclass(frozen=True)
class Played:
    audio: Audio
    report: Report


def play(
    notes: list[Note],
    folder: Path,
    settings: str = "",
    *,
    pedal: list[Pedal] | None = None,
    as_midi: bool = False,
    unisons: bool = False,
) -> Played:
    """Renders `notes` and the sustain `pedal` moves, written as a MusicXML score (or a MIDI file,
    `as_midi`), with piano-lab's built-in settings plus `settings` (TOML), at full scale unless
    they set the gain (`at_full_scale`), and measures the result. The user's own settings.toml
    never applies.

    Each key has one string unless `unisons`: most tests measure a string's own physics, which the
    beats of a key's other strings would blur. With `unisons`, the keys are strung as the built-in
    piano is."""
    settings = at_full_scale(settings)
    if not unisons:
        settings = one_string(settings)
    folder.mkdir(parents=True, exist_ok=True)
    if as_midi:
        piece = folder / "piece.mid"
        piece.write_bytes(midi_file(notes, pedal))
    else:
        piece = folder / "piece.musicxml"
        piece.write_text(score(notes, pedal=pedal), encoding="utf-8")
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
