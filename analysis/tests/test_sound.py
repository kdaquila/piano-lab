"""Sound-quality tests: the real piano-lab, rendered and measured with the same analysis agents
use. How the engine works inside (exact timing, allocation, determinism, clicks, settings) is
tested in C++, next to it."""

import math
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.measure import level

from .piano import Note, Pedal, available, play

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
    """With no extra loss for the high partials, so the note's level falls at the string's pace."""
    played = play(
        [Note(A4, start=0.0, beats=1.0)], tmp_path, "[string]\nreleaseT60 = 0.4\n" + NO_PARTIAL_LOSS
    )
    (note,) = played.report.notes
    held, released = note.decay
    assert held.t60 == pytest.approx(decay_t60(A4), rel=0.05)
    assert released.start == pytest.approx(1.0, abs=0.06)
    assert released.t60 == pytest.approx(0.4, rel=0.05)
    # The render runs until the piano is silent: below -100 dB, 0.4 s for every 60 dB down.
    assert played.audio.duration == pytest.approx(
        1.0 + 0.4 * (released.start_db + 100) / 60, abs=0.05
    )
    curve = level(played.audio)
    assert float(np.min(curve.db[curve.times > 1.0])) < -90.0


#: Held-note decay times for the decay tests: 20 s at A0, 2 s at C8, spread evenly between on a
#: log scale.
DECAY = "[string]\ndecayT60Low = 20\ndecayT60High = 2\n"

#: Within a `[string]` section: no extra loss for the high partials, so every partial, and the
#: note's level, decays at the string's own pace.
NO_PARTIAL_LOSS = "partialLossT60 = 1000\n"


def decay_t60(midi: int, low: float = 30.0, high: float = 1.0) -> float:
    """A held note's T60: `low` at A0 and `high` at C8 (piano-lab's built-in values by default),
    spread evenly between on a log scale."""
    return float(low * (high / low) ** ((midi - 21) / 87))


@pytest.mark.parametrize("midi", [21, 45, A4, 84, 108])
def test_a_held_note_dies_away_in_its_decay_time(midi: int, tmp_path: Path) -> None:
    """A0, A2, A4, C6 and C8, held for 3 s (C8 for 1 s, before it fades into silence): the
    fundamental dies at the string's own pace."""
    beats = 1.0 if midi == 108 else 3.0
    played = play([Note(midi, start=0.0, beats=beats)], tmp_path, DECAY)
    (note,) = played.report.notes
    fundamental = note.partials[0]
    assert fundamental.hz == pytest.approx(equal_temperament(midi), rel=0.001)
    assert fundamental.t60 == pytest.approx(decay_t60(midi, 20.0, 2.0), rel=0.03)


def test_the_top_keys_have_no_dampers(tmp_path: Path) -> None:
    """Above F#6 a released key rings on at its own pace, as on a grand; F#6 is damped."""
    for midi, damped in [(90, True), (91, False), (100, False)]:
        played = play(
            [Note(midi, start=0.0, beats=0.5)], tmp_path / str(midi), DECAY + NO_PARTIAL_LOSS
        )
        (note,) = played.report.notes
        own = decay_t60(midi, 20.0, 2.0)
        if damped:
            held, released = note.decay
            assert held.t60 == pytest.approx(own, rel=0.05)
            assert released.t60 == pytest.approx(0.25, rel=0.05)
        else:
            (ringing,) = note.decay
            assert ringing.t60 == pytest.approx(own, rel=0.03)
            assert ringing.end > 1.0 + own * 0.5


def test_notes_start_when_they_are_played(tmp_path: Path) -> None:
    notes = [Note(60, start=0.0, beats=0.5), Note(64, start=0.5, beats=0.5), Note(67, 1.25, 0.5)]
    played = play(notes, tmp_path)
    assert [n.onset for n in played.report.notes] == [
        pytest.approx(0.0, abs=0.005),
        pytest.approx(0.5, abs=0.005),
        pytest.approx(1.25, abs=0.005),
    ]
    assert [[p.note for p in n.pitches] for n in played.report.notes] == [["C4"], ["E4"], ["G4"]]


# --- Partials ------------------------------------------------------------------------------------

#: The hammers for the partial tests, set out in full so the tests say what they expect: struck
#: at 1/8 of the string at A0 and 1/16 at C8, with contacts of 4 ms and 0.7 ms. The partials all
#: decay at the string's pace, so their levels stay as the hammer started them.
HAMMER = (
    "[hammer]\nstrikePositionLow = 0.125\nstrikePositionHigh = 0.0625\n"
    "massLow = 11\nmassHigh = 3.5\nstiffnessLow = 6800\nstiffnessHigh = 70000\n"
    "[string]\n" + NO_PARTIAL_LOSS
)


def along_keyboard(low: float, high: float, midi: int) -> float:
    """`low` at A0 and `high` at C8, spread evenly between on a log scale."""
    return float(low * (high / low) ** ((midi - 21) / 87))


def partial_db(midi: int, number: int) -> float:
    """How loud `HAMMER` starts partial `number` of `midi`, in dB against its fundamental: the
    strike position's sin(n pi b) times the contact's 1 / (1 + (2 f t)^2)."""
    position = along_keyboard(0.125, 0.0625, midi)
    mass = along_keyboard(11.0, 3.5, midi) / 1000.0
    contact = math.pi * math.sqrt(mass / along_keyboard(6800.0, 70000.0, midi))
    f0 = equal_temperament(midi)

    def strength(n: int) -> float:
        return abs(math.sin(n * math.pi * position)) / (1.0 + (2.0 * n * f0 * contact) ** 2)

    return 20.0 * math.log10(strength(number) / strength(1))


@pytest.mark.parametrize("midi", [21, 33, A4, 96, 108])
def test_a_note_sounds_its_harmonic_partials(midi: int, tmp_path: Path) -> None:
    """A0, A1, A4, C7 and C8: every partial at a whole multiple of the fundamental, none at or
    above the Nyquist frequency, and as many as fit below it (up to 40, the most reported)."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    f0 = equal_temperament(midi)
    numbers = [p.hz / f0 for p in note.partials]
    assert all(abs(n - round(n)) < 0.001 for n in numbers), numbers
    assert all(p.hz < played.audio.rate / 2 for p in note.partials)
    if midi == 108:
        # C8 (4186 Hz): 5 partials fit below 24 kHz, and the 6th (25 kHz) is left out.
        assert [round(n) for n in numbers] == [1, 2, 3, 4, 5]


@pytest.mark.parametrize("midi", [33, A4, 96])
def test_the_partials_are_as_loud_as_the_hammer_makes_them(midi: int, tmp_path: Path) -> None:
    """A1, A4 and C7: each partial within 1 dB of the model's level, down to 40 dB below the
    fundamental."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    f0 = equal_temperament(midi)
    fundamental = next(p for p in note.partials if abs(p.hz / f0 - 1.0) < 0.001)
    checked = 0
    for p in note.partials:
        number = round(p.hz / f0)
        expected = partial_db(midi, number)
        if expected > -40.0:
            assert p.db - fundamental.db == pytest.approx(expected, abs=1.0), number
            checked += 1
    assert checked >= (3 if midi == 96 else 8)


def test_a_strike_cant_sound_the_partials_with_a_node_where_it_lands(tmp_path: Path) -> None:
    """A0 struck at 1/8 of its length: the 8th and 16th partials are missing, while their
    neighbours sound."""
    played = play([Note(21, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    numbers = {round(p.hz / equal_temperament(21)) for p in note.partials}
    assert {7, 9, 15, 17} <= numbers
    assert not {8, 16} & numbers


def test_more_detail_adds_partials_and_changes_nothing_else(tmp_path: Path) -> None:
    """A4 with one mode (a sine) and with every partial: the same pitch, decay and peak."""
    sine = play([Note(A4, start=0.0, beats=2.0)], tmp_path / "sine", "[string]\ndetail = 1\n")
    rich = play([Note(A4, start=0.0, beats=2.0)], tmp_path / "rich")
    (one,) = sine.report.notes
    (every,) = rich.report.notes
    assert len(one.partials) == 1
    assert len(every.partials) > 10
    assert every.pitches[0].hz == pytest.approx(one.pitches[0].hz, abs=0.01)
    assert every.partials[0].t60 == pytest.approx(one.partials[0].t60, rel=0.03)
    assert rich.report.sample_peak_db == pytest.approx(sine.report.sample_peak_db, abs=0.3)


# --- Partial decay -------------------------------------------------------------------------------


def partial_t60(midi: int, number: int, loss_t60: float, held_t60: float) -> float:
    """The T60 of partial `number` of `midi`: the string's own decay rate (from `held_t60`)
    plus b3 (omega_n^2 - omega_1^2), with b3 set so the extra loss alone gives a 10 kHz partial a
    T60 of `loss_t60`."""
    sixty = math.log(1000.0)
    omega = 2.0 * math.pi * equal_temperament(midi)
    b3 = sixty / (loss_t60 * (2.0 * math.pi * 10_000.0) ** 2)
    rate = sixty / held_t60 + b3 * ((number * omega) ** 2 - omega**2)
    return sixty / rate


@pytest.mark.parametrize("midi", [33, 45, A4])
def test_each_partial_dies_at_its_own_pace(midi: int, tmp_path: Path) -> None:
    """A1, A2 and A4 held for 3 s: every partial loud enough to measure (within 40 dB of the
    loudest) falls at the model's rate, and the higher ones fall faster."""
    settings = DECAY + "partialLossT60 = 0.2\n"
    played = play([Note(midi, start=0.0, beats=3.0)], tmp_path, settings)
    (note,) = played.report.notes
    f0 = equal_temperament(midi)
    loudest = max(p.db for p in note.partials)
    checked = []
    for p in note.partials:
        if p.db < loudest - 40.0 or p.t60 is None:
            continue
        number = round(p.hz / f0)
        expected = partial_t60(midi, number, 0.2, decay_t60(midi, 20.0, 2.0))
        assert p.t60 == pytest.approx(expected, rel=0.05), number
        checked.append((number, p.t60))
    assert len(checked) >= 5
    assert [t60 for _, t60 in checked] == sorted((t60 for _, t60 in checked), reverse=True)


def test_a_re_strike_brightens_a_ringing_note_again(tmp_path: Path) -> None:
    """A2 held 3 s, its high partials faded, then struck again: they are back."""
    notes = [Note(45, start=0.0, beats=3.0), Note(45, start=3.0, beats=1.0)]
    played = play(notes, tmp_path)
    first, again = played.report.notes
    by_number = {round(p.hz / equal_temperament(45)): p.db for p in first.partials}
    later = {round(p.hz / equal_temperament(45)): p.db for p in again.partials}
    # The fifth partial starts each strike the same, measured from just after each onset.
    assert later[5] - later[1] == pytest.approx(by_number[5] - by_number[1], abs=1.0)


@pytest.mark.parametrize("as_midi", [False, True], ids=["musicxml", "midi"])
def test_a_key_released_under_the_pedal_rings_until_the_pedal_comes_up(
    as_midi: bool, tmp_path: Path
) -> None:
    """A4 held for half a second with the pedal down from the start: it rings on at its held
    pace past its release, and the damper stops it once the pedal comes up at 2 s. As a MusicXML
    score's pedal markings and as a MIDI file's controller 64."""
    played = play(
        [Note(A4, start=0.0, beats=0.5)],
        tmp_path,
        "[string]\nreleaseT60 = 0.4\n" + NO_PARTIAL_LOSS,
        pedal=[Pedal(0.0, down=True), Pedal(2.0, down=False)],
        as_midi=as_midi,
    )
    (note,) = played.report.notes
    held, released = note.decay
    assert held.t60 == pytest.approx(decay_t60(A4), rel=0.05)
    assert released.start == pytest.approx(2.0, abs=0.06)
    assert released.t60 == pytest.approx(0.4, rel=0.05)
