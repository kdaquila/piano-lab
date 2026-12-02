"""Sound-quality tests: the real piano-lab, rendered and measured with the same analysis agents
use. How the engine works inside (exact timing, allocation, determinism, clicks, settings) is
tested in C++, next to it."""

import itertools
import math
from pathlib import Path

import numpy as np
import pytest

from pianolab_analysis.measure import Partial, level, partial_ratio

from .piano import Note, Pedal, available, play

pytestmark = pytest.mark.skipif(
    not available(), reason="plays piano-lab: run through `npm run test:analysis`"
)

A4 = 69


def equal_temperament(midi: int, a4_hz: float = 440.0) -> float:
    return float(a4_hz * 2.0 ** ((midi - A4) / 12.0))


def stiffness(midi: int, scale: float = 1.0) -> float:
    """The inharmonicity coefficient B of `midi`'s string, with piano-lab's built-in strings:
    Rigaud et al.'s treble line plus the bass strings' share, 1.4e-4 at A0 and 2.9 times less
    each octave up, times `scale`."""
    treble = math.exp(9.26e-2 * midi - 13.64)
    bass = 1.4e-4 * 2.9 ** (-(midi - 21) / 12)
    return float(scale * (treble + bass))


def octave_type(midi: int, bass_octave: float = 4.5) -> float:
    """Which partials the octave from `midi` up lines up (the lower note's 2 rho with the upper's
    rho): Rigaud et al.'s rho, with piano-lab's built-in octave type in the bass."""
    return (bass_octave - 1.0) / 2.0 * (1.0 - math.erf((midi - 60.0) / 25.0)) + 1.0


def stretch_cents(scale: float = 1.0) -> dict[int, float]:
    """Every key's cents from equal temperament once stretch-tuned, for the built-in strings
    times `scale`: the temperament octave A3-A4 set first, A3 an octave from A4 and the keys
    between dividing it evenly, then every other key by octaves out from those."""

    def widening(lower: int) -> float:
        rho = octave_type(lower)
        low, high = stiffness(lower, scale), stiffness(lower + 12, scale)
        fundamentals = math.sqrt((1 + low * 4 * rho * rho) / (1 + high * rho * rho))
        return 1200.0 * math.log2(fundamentals * math.sqrt((1 + high) / (1 + low)))

    cents = {A4: 0.0, A4 - 12: -widening(A4 - 12)}
    for midi in range(A4 - 11, A4):
        cents[midi] = cents[A4 - 12] * (A4 - midi) / 12
    for midi in range(A4 + 1, 109):
        cents[midi] = cents[midi - 12] + widening(midi - 12)
    for midi in range(A4 - 13, 20, -1):
        cents[midi] = cents[midi + 12] - widening(midi)
    return cents


_STRETCH = stretch_cents()


def tuned(midi: int) -> float:
    """`midi`'s pitch on the built-in piano, stretch-tuned."""
    return float(equal_temperament(midi) * 2.0 ** (_STRETCH[midi] / 1200.0))


def partial_hz(midi: int, number: int) -> float:
    """Where the stiff-string law puts partial `number` of `midi`, with the built-in strings."""
    return tuned(midi) * float(partial_ratio(number, stiffness(midi)))


def partial_number(midi: int, hz: float) -> int:
    """Which partial of `midi`, with the built-in strings, sounds nearest `hz`."""
    return min(range(1, 65), key=lambda n: abs(partial_hz(midi, n) - hz))


@pytest.mark.parametrize("midi", [21, 33, 60, A4, 96, 108])
def test_every_key_plays_its_own_stretched_pitch(midi: int, tmp_path: Path) -> None:
    """A0, A1, middle C, A4, C7 and C8: each at its stretch-tuned pitch, to a tenth of a cent,
    and the analysis reports how far it is from equal temperament."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path)
    (note,) = played.report.notes
    (pitch,) = note.pitches
    assert pitch.hz == pytest.approx(tuned(midi), rel=0.1 / 1200 * math.log(2))
    assert pitch.cents == pytest.approx(_STRETCH[midi], abs=0.1)


def test_the_stretch_follows_the_railsback_curve() -> None:
    """The built-in tuning, from the model the engine uses: near equal temperament in the middle,
    flat toward the bass and sharp toward the treble, rising all the way, within the range
    measured on real pianos."""
    cents = [_STRETCH[midi] for midi in range(21, 109)]
    assert all(later > earlier for earlier, later in itertools.pairwise(cents))
    assert abs(_STRETCH[60]) < 3.0
    assert -35.0 < _STRETCH[21] < -10.0
    assert 20.0 < _STRETCH[108] < 45.0


@pytest.mark.parametrize(
    "settings",
    ["[tuning]\nstretch = 0\n", "[string]\ninharmonicity = 0\n"],
    ids=["no-stretch", "harmonic"],
)
def test_without_stretch_every_key_is_equal_tempered(settings: str, tmp_path: Path) -> None:
    """With the stretch off, or with harmonic strings that need none: A0, A4 and C8 at strict
    equal temperament."""
    notes = [Note(midi, start=2.0 * i, beats=1.5) for i, midi in enumerate([21, A4, 108])]
    played = play(notes, tmp_path, settings)
    for midi, note in zip([21, A4, 108], played.report.notes, strict=True):
        assert note.pitches[0].hz == pytest.approx(equal_temperament(midi), rel=1e-5), midi


def _partial_near(found: list[Partial], hz: float) -> float:
    return min((p.hz for p in found), key=lambda f: abs(f - hz))


@pytest.mark.parametrize(
    ("lower", "upper_partial"), [(57, 3), (96, 1)], ids=["A3-A4 6:3", "C7-C8 2:1"]
)
def test_stretched_octaves_line_up_where_equal_temperament_beats(
    lower: int, upper_partial: int, tmp_path: Path
) -> None:
    """A3-A4, whose octave type is 6:3 (A3's 6th partial on A4's 3rd), and C7-C8, nearly 2:1:
    each note played alone, the paired partials measured. Stretched, they beat far slower than in
    equal temperament, and slower than about once a second in the middle."""

    def mismatch(settings: str, folder: str) -> float:
        notes = [Note(lower, start=0.0, beats=1.5), Note(lower + 12, start=2.0, beats=1.5)]
        played = play(notes, tmp_path / folder, settings)
        low, high = played.report.notes
        target = upper_partial * tuned(lower + 12)
        return abs(_partial_near(low.partials, target) - _partial_near(high.partials, target))

    stretched = mismatch("", "stretched")
    equal = mismatch("[tuning]\nstretch = 0\n", "equal")
    assert stretched < equal / 5
    if lower == 57:
        assert stretched < 0.3
        assert equal > 1.0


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
    assert fundamental.hz == pytest.approx(tuned(midi), rel=0.001)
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
    strike position's sin(n pi b) times the contact's 1 / (1 + (2 f t)^2), at the partial's real
    frequency."""
    position = along_keyboard(0.125, 0.0625, midi)
    mass = along_keyboard(11.0, 3.5, midi) / 1000.0
    contact = math.pi * math.sqrt(mass / along_keyboard(6800.0, 70000.0, midi))

    def strength(n: int) -> float:
        hz = partial_hz(midi, n)
        return abs(math.sin(n * math.pi * position)) / (1.0 + (2.0 * hz * contact) ** 2)

    return 20.0 * math.log10(strength(number) / strength(1))


@pytest.mark.parametrize("midi", [21, 33, A4, 96, 108])
def test_a_note_sounds_its_stiff_strings_partials(midi: int, tmp_path: Path) -> None:
    """A0, A1, A4, C7 and C8: every partial where the stiff-string law puts it, none at or above
    the Nyquist frequency, and as many as fit below it (up to 40, the most reported)."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    for p in note.partials:
        assert p.hz == pytest.approx(partial_hz(midi, partial_number(midi, p.hz)), rel=0.0005)
    assert all(p.hz < played.audio.rate / 2 for p in note.partials)
    if midi == 108:
        # C8 (4186 Hz) is stiff enough that only 4 partials fit below 24 kHz: its 5th would sound
        # at 26.6 kHz, where a harmonic string's sounds at 20.9 kHz.
        assert [partial_number(midi, p.hz) for p in note.partials] == [1, 2, 3, 4]


@pytest.mark.parametrize(("midi", "within"), [(21, 0.05), (A4, 0.03), (96, 0.03)])
def test_the_analysis_measures_each_strings_inharmonicity(
    midi: int, within: float, tmp_path: Path
) -> None:
    """A0, A4 and C7: the B the analysis fits to each note's partials is the model's."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    (pitch,) = note.pitches
    assert pitch.inharmonicity == pytest.approx(stiffness(midi), rel=within)


def test_harmonic_strings_sound_as_before(tmp_path: Path) -> None:
    """With an inharmonicity of 0, A1's partials are whole multiples of its pitch, and the
    analysis measures no inharmonicity."""
    played = play([Note(33, start=0.0, beats=1.5)], tmp_path, HAMMER + "inharmonicity = 0\n")
    (note,) = played.report.notes
    f0 = equal_temperament(33)
    numbers = [p.hz / f0 for p in note.partials]
    assert all(abs(n - round(n)) < 0.001 for n in numbers), numbers
    assert note.pitches[0].inharmonicity == pytest.approx(0.0, abs=1e-6)


def test_the_analysis_names_every_key(tmp_path: Path) -> None:
    """A0 to C8, one after another: each named as itself, stretch-tuned stiff strings and all.
    Every key has a damper here, and each is held until the next is struck: an undamped top key
    still ringing loudly half a second on is named again with the next one, and a bass key's
    release on its own can count as an onset, neither of which is what this checks."""
    keys = range(21, 109)
    notes = [Note(midi, start=0.5 * i, beats=0.5) for i, midi in enumerate(keys)]
    played = play(notes, tmp_path, "[string]\nhighestDamper = 108\n")
    names = [[p.note for p in n.pitches][:1] for n in played.report.notes]
    expected = [[pitch_name(midi)] for midi in keys]
    assert names == expected


def pitch_name(midi: int) -> str:
    names = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
    return f"{names[midi % 12]}{midi // 12 - 1}"


@pytest.mark.parametrize("midi", [33, A4, 96])
def test_the_partials_are_as_loud_as_the_hammer_makes_them(midi: int, tmp_path: Path) -> None:
    """A1, A4 and C7: each partial within 1 dB of the model's level, down to 40 dB below the
    fundamental."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    fundamental = next(p for p in note.partials if partial_number(midi, p.hz) == 1)
    checked = 0
    for p in note.partials:
        number = partial_number(midi, p.hz)
        expected = partial_db(midi, number)
        if expected > -40.0:
            assert p.db - fundamental.db == pytest.approx(expected, abs=1.0), number
            checked += 1
    assert checked >= (3 if midi == 96 else 8)


def test_a_strike_cant_sound_the_partials_with_a_node_where_it_lands(tmp_path: Path) -> None:
    """A0 struck at 1/8 of its length: the 8th and 16th partials are missing, while their
    neighbours sound. A stiff string's mode shapes are sines, as a flexible one's are."""
    played = play([Note(21, start=0.0, beats=1.5)], tmp_path, HAMMER)
    (note,) = played.report.notes
    numbers = {partial_number(21, p.hz) for p in note.partials}
    assert {7, 9, 15, 17} <= numbers
    assert not {8, 16} & numbers


def test_more_detail_adds_partials_and_changes_nothing_else(tmp_path: Path) -> None:
    """A4 with one mode (a sine) and with every partial: the same pitch, decay and peak. On
    harmonic strings, whose peak doesn't wander as a stiff string's does."""
    harmonic = "[string]\ninharmonicity = 0\n"
    sine = play([Note(A4, start=0.0, beats=2.0)], tmp_path / "sine", harmonic + "detail = 1\n")
    rich = play([Note(A4, start=0.0, beats=2.0)], tmp_path / "rich", harmonic)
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
    plus b3 (omega_n^2 - omega_1^2) at the partial's real frequency, with b3 set so the extra loss
    alone gives a 10 kHz partial a T60 of `loss_t60`."""
    sixty = math.log(1000.0)
    omega = 2.0 * math.pi * tuned(midi)
    partial = 2.0 * math.pi * partial_hz(midi, number)
    b3 = sixty / (loss_t60 * (2.0 * math.pi * 10_000.0) ** 2)
    rate = sixty / held_t60 + b3 * (partial**2 - omega**2)
    return sixty / rate


@pytest.mark.parametrize("midi", [33, 45, A4])
def test_each_partial_dies_at_its_own_pace(midi: int, tmp_path: Path) -> None:
    """A1, A2 and A4 held for 3 s: every partial loud enough to measure (within 40 dB of the
    loudest) falls at the model's rate, and the higher ones fall faster."""
    settings = DECAY + "partialLossT60 = 0.2\n"
    played = play([Note(midi, start=0.0, beats=3.0)], tmp_path, settings)
    (note,) = played.report.notes
    loudest = max(p.db for p in note.partials)
    checked = []
    for p in note.partials:
        if p.db < loudest - 40.0 or p.t60 is None:
            continue
        number = partial_number(midi, p.hz)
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
    by_number = {partial_number(45, p.hz): p.db for p in first.partials}
    later = {partial_number(45, p.hz): p.db for p in again.partials}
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


# --- The attack (step 4.1): today's strike, before milestone 4's hammer ------------------------


@pytest.mark.parametrize("midi", [33, 60, 96])
def test_todays_strike_is_no_brighter_when_harder(midi: int, tmp_path: Path) -> None:
    """Velocity only scales the level so far: a soft note is a quieter copy of a loud one. The
    hammer of step 4.2 changes this; until then, the measurement must see no difference."""
    loud = play([Note(midi, start=0.0, beats=1.0, loudness=1.0)], tmp_path / "loud")
    soft = play([Note(midi, start=0.0, beats=1.0, loudness=0.25)], tmp_path / "soft")
    loud_values = [value for _, value in loud.report.notes[0].attack.brightness]
    soft_values = [value for _, value in soft.report.notes[0].attack.brightness]
    assert len(loud_values) == len(soft_values) > 0
    for hard, gentle in zip(loud_values, soft_values, strict=True):
        assert hard == pytest.approx(gentle, rel=0.01)
    # High partials die faster than the fundamental (step 2.2), so the tone darkens as it rings.
    assert loud_values[-1] <= loud_values[0]


def test_the_rise_follows_the_attack_time(tmp_path: Path) -> None:
    """The level glides to the struck one with `string.attackT60`: an exponential approach, whose
    10% to 90% rise is ln 9 of its time constant, T60 / ln 1000. Held without decaying, so the
    level's peak is the struck one."""
    attack_t60 = 0.2
    steady = "decayT60Low = 120\ndecayT60High = 120\n" + NO_PARTIAL_LOSS
    played = play(
        # After a moment's silence, against which the rise is measured.
        [Note(60, start=0.5, beats=1.0)],
        tmp_path,
        f"[string]\nattackT60 = {attack_t60}\n" + steady,
    )
    expected = attack_t60 / math.log(1000) * math.log(9)
    assert played.report.notes[0].attack.rise == pytest.approx(expected, rel=0.05)
