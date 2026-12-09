"""Sound-quality tests: the real piano-lab, rendered and measured with the same analysis agents
use. How the engine works inside (exact timing, allocation, determinism, clicks, settings) is
tested in C++, next to it."""

import functools
import itertools
import math
from pathlib import Path

import numpy as np
import pytest
from scipy.signal.windows import blackmanharris

from pianolab_analysis.audio import Audio
from pianolab_analysis.measure import (
    STEADY_DB_PER_S,
    DecayStage,
    Partial,
    beats,
    decay,
    level,
    partial_ratio,
    partials,
)
from pianolab_analysis.report import Note as Heard
from pianolab_analysis.report import Report, analyse

from .piano import Note, Pedal, Played, available, play
from .strings import (
    A4,
    MOST_GIVE,
    Strings,
    board_loss_factor,
    equal_temperament,
    octave_type,
    presets,
    stretch_cents,
    strike,
    toml_values,
)

pytestmark = pytest.mark.skipif(
    not available(), reason="plays piano-lab: run through `npm run test:analysis`"
)

#: piano-lab's built-in strings: the concert grand's.
BUILT_IN = Strings(presets()["concertGrand"])
_STRETCH = stretch_cents(BUILT_IN)


def plainly(midi: int) -> float:
    """How loud the tests of the plain string play `midi`, as a share of full velocity. Played hard,
    a string stretches as it swings (step 5.3): a fortissimo glides up to two cents sharp, and in
    the bass phantom partials and longitudinal modes ring among its partials. These tests check
    the string as it was before step 5.3, so they play where the glide is too small to measure:
    below C7 at 0.4 (MIDI velocity 51), under 0.05 cents on the built-in strings (0.2 on the
    other presets'), and the bass's phantoms and longitudinal modes some 25 dB under the partials
    beside them (`own_partials` tells them apart). Played softer, the analysis starts to miss
    notes. The top strings, short and tight, glide a hundredth of a cent even at 0.7
    (MIDI velocity 89), C7 to B7, and C8 hardly at all at full velocity; played softer they
    ring too quietly to measure on every preset (step 4.4: the top keys ring quieter until
    milestone 6)."""
    if midi < 96:
        return 0.4
    return 0.7 if midi < 108 else 1.0


def tuned(midi: int) -> float:
    """`midi`'s pitch on the built-in piano, stretch-tuned for its strings alone. On the board
    (step 6.4) it sounds within `BOARD_CENTS` of that; A4 exactly."""
    return float(equal_temperament(midi) * 2.0 ** (_STRETCH[midi] / 1200.0))


#: How far the board moves a key's stretch-tuned pitch from `tuned`, at most, in cents, with one
#: string a key, as most of these tests play: the board pulls each partial a little, by its give
#: at the partial's frequency, and the tuner lines up the octaves as they sound there, following
#: the pull across neighbouring keys (step 6.4). 2.5 cents at most on the built-in piano; where,
#: only the engine knows (its own tests check it to a billionth of a cent).
BOARD_CENTS = 3.0

#: How far the board pulls a single partial from where the stiff-string law puts it, at most, in
#: cents: a partial on one of the board's modes is pulled most (step 6.4), as A1's 2nd is, 10
#: cents, by the mode near 110 Hz.
PARTIAL_CENTS = 12.0


def cents_apart(hz: float, reference: float) -> float:
    """How many cents `hz` is above `reference`."""
    return 1200.0 * math.log2(hz / reference)


def on_board(midi: int, hz: float) -> bool:
    """Whether `hz` is `midi`'s pitch on the built-in piano's board: A4 at its tuning pitch, to
    a tenth of a cent, and every other key within `BOARD_CENTS` of `tuned`."""
    within = 0.1 if midi == A4 else BOARD_CENTS
    return abs(cents_apart(hz, tuned(midi))) <= within


def stiffness(midi: int) -> float:
    """The inharmonicity coefficient B of `midi`'s string, with the built-in strings, tuned."""
    return BUILT_IN.b(midi, tuned(midi))


def rigaud(midi: int) -> float:
    """Rigaud, David and Daudet's treble line of B, fitted over six pianos (JASA 133(5), 2013),
    which step 3.1 used before the strings had a design."""
    return math.exp(9.26e-2 * midi - 13.64)


def partial_hz(midi: int, number: int, pitch: float | None = None) -> float:
    """Where the stiff-string law puts partial `number` of `midi`, with the built-in strings,
    sounding at `pitch` (by default, `tuned`)."""
    return (pitch or tuned(midi)) * float(partial_ratio(number, stiffness(midi)))


def partial_number(midi: int, hz: float, pitch: float | None = None) -> int:
    """Which partial of `midi`, with the built-in strings, sounding at `pitch`, is nearest `hz`."""
    return min(range(1, 65), key=lambda n: abs(partial_hz(midi, n, pitch) - hz))


def own_partials(midi: int, found: list[Partial], pitch: float) -> dict[int, Partial]:
    """The string's own partials among the peaks `found` in `midi`'s note, sounding at `pitch`,
    by number: for each, the strongest peak within `PARTIAL_CENTS` of where the stiff-string law
    puts it. The rest are phantom partials, at the sums of two (step 5.3): near a string's own in
    the bass, but far weaker."""
    own: dict[int, Partial] = {}
    for p in found:
        number = partial_number(midi, p.hz, pitch)
        if abs(cents_apart(p.hz, partial_hz(midi, number, pitch))) > PARTIAL_CENTS:
            continue
        if number not in own or p.db > own[number].db:
            own[number] = p
    return own


def fundamental_of(note: Heard) -> Partial:
    """The partial at `note`'s first pitch: not the lowest heard, as the board's lowest modes ring
    faintly under every note (step 6.5)."""
    pitch = note.pitches[0].hz
    return min(note.partials, key=lambda p: abs(p.hz - pitch))


#: The board's modes ring below this (the built-in grand's highest solved mode is about 1.2 kHz).
BOARD_MODES_BELOW_HZ = 1500.0
#: Struck once, the board's modes ring this far under the note's loudest partial, and more.
BOARD_MODES_UNDER_DB = 30.0


def is_board_mode(p: Partial, note: Heard) -> bool:
    """Whether `p` may be one of the board's modes ringing faintly under `note` (step 6.5): low, and
    far under the note's loudest partial."""
    loudest = max(q.db for q in note.partials)
    return p.hz < BOARD_MODES_BELOW_HZ and p.db < loudest - BOARD_MODES_UNDER_DB


def is_stretched(midi: int, hz: float, within: float, pitch: float) -> bool:
    """Whether `hz` is what a loud string's stretch adds to `midi`'s note (step 5.3): a phantom
    partial, within `within` (a fraction) of the sum of two partials, or a longitudinal mode,
    which rings within a quarter of the sums' spacing (twice the pitch) of where its design puts
    it, kept that far from the nearest sum. The note sounds at `pitch`."""
    own = np.array([partial_hz(midi, n, pitch) for n in range(1, 65)])
    sums = own[:, None] + own[None, :]
    if np.any(np.abs(hz / sums - 1.0) <= within):
        return True
    reach = tuned(midi) / 2.0
    return any(abs(hz - BUILT_IN.longitudinal_hz(midi, k)) <= reach + 1e-9 for k in range(1, 17))


@pytest.mark.parametrize("midi", [21, 33, 60, A4, 96, 108])
def test_every_key_plays_its_own_stretched_pitch(midi: int, tmp_path: Path) -> None:
    """A0, A1, middle C, A4, C7 and C8: each at its stretch-tuned pitch on the board (A4 to a
    tenth of a cent), and the analysis reports how far it is from equal temperament."""
    played = play([Note(midi, start=0.0, beats=1.5, loudness=plainly(midi))], tmp_path)
    (note,) = played.report.notes
    (pitch,) = note.pitches
    assert on_board(midi, pitch.hz), pitch.hz
    assert pitch.cents == pytest.approx(cents_apart(pitch.hz, equal_temperament(midi)), abs=0.1)


def test_the_stretch_follows_the_railsback_curve() -> None:
    """The built-in tuning, from the model the engine uses: near equal temperament in the middle,
    flat toward the bass and sharp toward the treble, rising octave by octave and, above the
    bass, key by key, within the range measured on real pianos. Key by key it dips a little at the
    bass break and the bottom keys, where the strings' stiffness does."""
    cents = [_STRETCH[midi] for midi in range(48, 109)]
    assert all(later > earlier for earlier, later in itertools.pairwise(cents))
    assert all(_STRETCH[m + 12] > _STRETCH[m] for m in range(21, 97))
    assert abs(_STRETCH[60]) < 3.0
    assert -35.0 < _STRETCH[21] < -5.0
    assert 20.0 < _STRETCH[108] < 45.0


@pytest.mark.parametrize(
    "settings",
    ["[tuning]\nstretch = 0\n", "[string]\ninharmonicity = 0\n"],
    ids=["no-stretch", "harmonic"],
)
def test_without_stretch_every_key_is_equal_tempered(settings: str, tmp_path: Path) -> None:
    """With the stretch off, A0, A4 and C8 at strict equal temperament, to a tenth of a cent, as
    `plainly` leaves them. Harmonic strings need no stretch of their own, only what the board's
    pull on their partials asks of the tuner: within `BOARD_CENTS` of it."""
    notes = [
        Note(midi, start=2.0 * i, beats=1.5, loudness=plainly(midi))
        for i, midi in enumerate([21, A4, 108])
    ]
    played = play(notes, tmp_path, settings)
    for midi, note in zip([21, A4, 108], played.report.notes, strict=True):
        within = BOARD_CENTS if "inharmonicity" in settings and midi != A4 else 0.1
        apart = cents_apart(note.pitches[0].hz, equal_temperament(midi))
        assert abs(apart) <= within, (midi, apart)


def _partial_near(found: list[Partial], hz: float) -> float:
    return min((p.hz for p in found), key=lambda f: abs(f - hz))


#: The octaves the tuning test listens to, by their lower notes: A2 to C7.
OCTAVES = [45, 52, 57, 64, 72, 84, 96]


def test_stretched_octaves_line_up_where_equal_temperament_beats(tmp_path: Path) -> None:
    """Octaves from A2 to C7, each note played alone, the partials each octave's type lines up
    measured (the whole ones nearest it: A3-A4's 6:3, A3's 6th partial on A4's 3rd, to C7-C8's
    2:1). Stretched, they sit less than half as far apart on average as in equal temperament
    (1.9 cents against 5.3). Not every one:
    the tuner follows the board's pull on the keys around each octave, and leaves one where a
    single mode of the board pulls a partial (step 6.4), as A3-A4's 6:3 is."""
    keys = sorted({midi for lower in OCTAVES for midi in (lower, lower + 12)})

    def mean_mismatch(settings: str, folder: str) -> float:
        notes = [
            Note(midi, start=2.0 * i, beats=1.5, loudness=plainly(midi))
            for i, midi in enumerate(keys)
        ]
        played = play(notes, tmp_path / folder, settings)
        heard = dict(zip(keys, played.report.notes, strict=True))
        apart = []
        for lower in OCTAVES:
            pair = max(1, round(octave_type(lower)))
            target = pair * tuned(lower + 12)
            low = _partial_near(heard[lower].partials, target)
            high = _partial_near(heard[lower + 12].partials, target)
            apart.append(abs(cents_apart(low, high)))
        return sum(apart) / len(apart)

    stretched = mean_mismatch("", "stretched")
    equal = mean_mismatch("[tuning]\nstretch = 0\n", "equal")
    assert stretched < equal / 2, (stretched, equal)


def test_the_tuning_reference_moves_every_pitch(tmp_path: Path) -> None:
    a4 = Note(A4, start=0.0, beats=1.5, loudness=plainly(A4))
    played = play([a4], tmp_path, "[tuning]\na4Hz = 432\n")
    (note,) = played.report.notes
    assert note.pitches[0].hz == pytest.approx(432.0, abs=0.05)


def test_a_full_strike_is_loud_but_doesnt_clip(tmp_path: Path) -> None:
    """One key, strung as the built-in piano is, at full velocity and the built-in volume: full
    scale is the loudest key's strike (step 6.5). (Several together can clip for now: nothing
    limits the sum.)"""
    played = play([Note(A4, start=0.0, beats=1.0)], tmp_path, "[string]\ngain = 1\n", unisons=True)
    assert played.report.sample_peak_db < 0.0
    (note,) = played.report.notes
    assert note.peak_db > -20.0


def test_the_damper_stops_a_note_in_its_release_time(tmp_path: Path) -> None:
    """Held, the note's level falls at about its fundamental's pace (`held_pace`); released, at
    the damper's."""
    played = play([Note(A4, start=0.0, beats=1.0)], tmp_path, "[string]\nreleaseT60 = 0.4\n")
    (note,) = played.report.notes
    held, released = note.decay
    assert held_pace(note, held)
    assert released.start == pytest.approx(1.0, abs=0.06)
    assert released.t60 == pytest.approx(0.4, rel=0.05)
    # The render runs until the piano is silent: the partials' sizes, summed, below -100 dB, 0.4 s
    # for every 60 dB down. The sum is the most they can add up to, so it's above the note's
    # measured level: here by about 10 dB, with A4's many partials.
    silent_at = 1.0 + 0.4 * (released.start_db + 100) / 60
    assert silent_at - 0.05 < played.audio.duration < silent_at + 0.4 * 15 / 60
    curve = level(played.audio)
    assert float(np.min(curve.db[curve.times > 1.0])) < -90.0


def partial_t60(midi: int, number: int, give: float) -> float:
    """The T60 of partial `number` of `midi`'s string on the built-in piano, held, on a bridge
    that gives `give` s/kg: from what it loses to the bridge, inside the string and to the air
    (steps 5.1 and 6.4), worked out independently of the engine (`strings.Strings.decay_rate`)."""
    return math.log(1000.0) / BUILT_IN.decay_rate(midi, tuned(midi), number, give)


def decays_on_board(midi: int, number: int, t60: float | None) -> bool:
    """Whether partial `number` of `midi`'s string dies as it can on a real board: no slower than
    on a rigid bridge, losing only what it loses inside itself and to the air, and no faster than
    the most the board can take, within 3%: what a board giving the most real boards give on
    average takes (`MOST_GIVE`), or on one of its modes, where the string and the mode ring
    together, half the mode's own rate, eta omega / 4. Where between, the board's modes decide
    (step 6.4): unevenly from key to key and partial to partial, as on a real piano, which only
    the engine solves. A partial measured as holding steady (no T60) passes when the slowest it
    may die is slower than the analysis tells from steady: A0's fundamental, which loses almost
    nothing to the air and its steel (step 7.3), may take 20 minutes."""
    own = BUILT_IN.decay_rate(midi, tuned(midi), number, 0.0)
    if t60 is None:
        return math.log(1000.0) / own * 1.03 > 60.0 / STEADY_DB_PER_S
    given = BUILT_IN.decay_rate(midi, tuned(midi), number, MOST_GIVE) - own
    on_mode = board_loss_factor() * 2.0 * math.pi * partial_hz(midi, number) / 4.0
    fastest = math.log(1000.0) / (own + max(given, on_mode))
    return fastest * 0.97 < t60 < math.log(1000.0) / own * 1.03


def held_pace(note: Heard, stage: DecayStage) -> bool:
    """Whether a held note's level falls at about its fundamental's pace, as measured: no slower,
    and at most twice as fast, as its higher partials, which the board takes more from, die
    sooner."""
    fundamental = fundamental_of(note).t60
    if stage.t60 is None or fundamental is None:
        return False
    return 0.5 * fundamental < stage.t60 <= fundamental * 1.03


@pytest.mark.parametrize("midi", [21, 45, A4, 84, 108])
def test_a_held_note_dies_away_in_its_decay_time(midi: int, tmp_path: Path) -> None:
    """A0, A2, A4, C6 and C8, held for 3 s (C8 for 1 s, before it fades into silence): the
    fundamental, at the key's pitch, dies at a pace the string and a real board can give it."""
    beats = 1.0 if midi == 108 else 3.0
    played = play([Note(midi, start=0.0, beats=beats, loudness=plainly(midi))], tmp_path)
    (note,) = played.report.notes
    fundamental = fundamental_of(note)
    assert on_board(midi, fundamental.hz), fundamental.hz
    assert decays_on_board(midi, 1, fundamental.t60), fundamental.t60


def test_the_top_keys_have_no_dampers(tmp_path: Path) -> None:
    """Above F#6 a released key rings on, as on a grand; F#6 is damped. What rings on after F#6's
    damper comes down is the undamped top answering its upper partials (its second is F#7), and
    that ringing holds up the top keys' own level a little: no faster than their fundamental."""
    for midi, damped in [(90, True), (91, False), (100, False)]:
        played = play([Note(midi, start=0.0, beats=0.5)], tmp_path / str(midi))
        (note,) = played.report.notes
        held, *after = note.decay
        fundamental = fundamental_of(note).t60
        assert fundamental is not None, midi
        assert held.t60 is not None, midi
        if damped:
            assert held_pace(note, held), midi
            # Released at 0.5 s, the damper cuts it at once: far faster than it was dying.
            released = after[0]
            assert released.start == pytest.approx(0.5, abs=0.1)
            assert released.t60 is not None
            assert released.t60 < held.t60 / 3.0
        else:
            # It rings on past the release in one stage, at about its own pace or slower.
            assert held.end > 0.6, midi
            assert 0.5 * fundamental < held.t60 <= 1.5 * fundamental, midi


def test_notes_start_when_they_are_played(tmp_path: Path) -> None:
    """Each key is held until the next is struck: a damper coming down partway through what the
    analysis listens to cuts the note short, which puts sidebands beside its partials (a few hertz
    away), and the analysis can name them as pitches of their own."""
    notes = [Note(60, start=0.0, beats=0.5), Note(64, start=0.5, beats=0.75), Note(67, 1.25, 0.5)]
    played = play(notes, tmp_path)
    assert [n.onset for n in played.report.notes] == [
        pytest.approx(0.0, abs=0.005),
        pytest.approx(0.5, abs=0.005),
        pytest.approx(1.25, abs=0.005),
    ]
    assert [[p.note for p in n.pitches] for n in played.report.notes] == [["C4"], ["E4"], ["G4"]]


# --- Partials ------------------------------------------------------------------------------------

#: The built-in piano, for the partials' tests.
HAMMER = ""


@functools.cache
def _struck(midi: int, velocity: float) -> dict[int, float]:
    return strike(BUILT_IN, midi, tuned(midi), velocity)


def partial_db(midi: int, number: int, velocity: float = 1.0) -> float:
    """How loud the built-in hammer, at `velocity`, leaves partial `number` of `midi`, in dB
    against its fundamental, worked out independently of the engine (`strings.strike`)."""
    sizes = _struck(midi, velocity)
    return 20.0 * math.log10(sizes[number] / sizes[1])


def faded_db(t60: float, length: float) -> float:
    """How much quieter a partial dying in `t60` seconds measures than the strike leaves it, in
    dB, as it fades over the `length` seconds the analysis listens to it (from 20 ms after the
    onset, under a Blackman-Harris window)."""
    times = 0.02 + np.arange(round(length * 48_000)) / 48_000.0
    window = blackmanharris(len(times), sym=False)
    rate = math.log(1000.0) / t60
    return float(20.0 * np.log10(np.sum(window * np.exp(-rate * times)) / np.sum(window)))


#: How long the partials' tests listen to a key, in seconds: the top keys' high partials die
#: within a tenth of a second, so the analysis hears C7 and C8 before they're gone.
LISTEN_TO = {96: 0.3, 108: 0.1}


def listened(played: Played, midi: int, start: float = 0.0) -> Report:
    """`played` measured over the `LISTEN_TO` seconds of `midi` from `start`, or all of it. The
    notes' times are then from `start`."""
    if midi not in LISTEN_TO:
        return played.report
    audio = played.audio
    first = round(start * audio.rate)
    last = first + round(LISTEN_TO[midi] * audio.rate)
    return analyse(Audio(samples=audio.samples[first:last], rate=audio.rate))


@pytest.mark.parametrize("midi", [21, 33, A4, 96, 108])
def test_a_note_sounds_its_stiff_strings_partials(midi: int, tmp_path: Path) -> None:
    """A0, A1, A4, C7 and C8: every partial where the stiff-string law puts it from the note's
    pitch, as the board pulls it (within `PARTIAL_CENTS`), none at or above the Nyquist
    frequency, and as many as fit below it (up to 40, the most reported). In the bass the
    analysis also hears the faint sound of the string's stretch: phantom partials and
    longitudinal modes (step 5.3)."""
    played = play([Note(midi, start=0.0, beats=1.5, loudness=plainly(midi))], tmp_path, HAMMER)
    report = listened(played, midi)
    (note,) = report.notes
    pitch = note.pitches[0].hz
    for p in note.partials:
        own = partial_hz(midi, partial_number(midi, p.hz, pitch), pitch)
        within = abs(cents_apart(p.hz, own)) <= PARTIAL_CENTS
        assert within or is_stretched(midi, p.hz, 0.002, pitch) or is_board_mode(p, note), p.hz
    assert all(p.hz < played.audio.rate / 2 for p in note.partials)
    if midi == 108:
        # C8 (4186 Hz) is stiff enough that only 4 partials fit below 24 kHz: its 5th would sound
        # at 26.6 kHz, where a harmonic string's sounds at 20.9 kHz. Its 4th, at 16.7 kHz, dies
        # within a few hundredths of a second, too soon for the analysis to hear it.
        numbers = [partial_number(midi, p.hz, pitch) for p in note.partials]
        assert numbers in ([1, 2, 3], [1, 2, 3, 4])


@pytest.mark.parametrize(
    ("midi", "within"), [(21, 0.05), (40, 0.05), (41, 0.05), (A4, 0.03), (96, 0.03)]
)
def test_the_analysis_measures_each_strings_inharmonicity(
    midi: int, within: float, tmp_path: Path
) -> None:
    """A0, E2 and F2 either side of the bass break, A4 and C7: the B the analysis fits to each
    note's partials is the one the strings' design gives."""
    played = play([Note(midi, start=0.0, beats=1.5)], tmp_path, HAMMER)
    report = listened(played, midi)
    (note,) = report.notes
    (pitch,) = note.pitches
    assert pitch.inharmonicity == pytest.approx(stiffness(midi), rel=within)


def test_the_built_in_strings_are_as_stiff_as_real_pianos(tmp_path: Path) -> None:
    """Over the plain strings, the concert grand's B is within about 20% of step 3.1's fitted
    curve (up to 22% below it in the top octave), and it jumps up at the bass break, F2, where
    the strings get longer: in the model, and as the analysis measures E2 and F2."""
    for midi in range(41, 109):
        assert 0.75 < stiffness(midi) / rigaud(midi) < 1.2, midi
    assert stiffness(41) > stiffness(40)
    notes = [Note(40, start=0.0, beats=1.5), Note(41, start=2.0, beats=1.5)]
    e2, f2 = play(notes, tmp_path, HAMMER).report.notes
    lower, upper = e2.pitches[0].inharmonicity, f2.pitches[0].inharmonicity
    assert lower is not None
    assert upper is not None
    assert upper > lower


@pytest.mark.parametrize("preset", ["concertGrand", "smallerGrand", "upright"])
def test_each_string_scale_plays_in_tune(preset: str, tmp_path: Path) -> None:
    """Each preset's strings and board, chosen whole: A0, F2, A4 and C8 each at the pitch stretch
    tuning gives those strings, as their board pulls it (`BOARD_CENTS`; A4 to a quarter of a
    cent), with each string's own B. Softly as they're played (`plainly`), the smaller pianos'
    bass strings still glide about 0.2 cents (step 5.3)."""
    strings = Strings(presets()[preset])
    stretch = stretch_cents(strings)
    keys = [21, 41, A4, 108]
    notes = [
        Note(midi, start=2.0 * i, beats=1.5, loudness=plainly(midi)) for i, midi in enumerate(keys)
    ]
    played = play(notes, tmp_path, toml_values(presets()[preset]))
    for midi, note in zip(keys, played.report.notes, strict=True):
        pitch = equal_temperament(midi) * 2.0 ** (stretch[midi] / 1200.0)
        within = 0.25 if midi == A4 else BOARD_CENTS
        assert abs(cents_apart(note.pitches[0].hz, pitch)) <= within, midi
        b = note.pitches[0].inharmonicity
        if b is not None:
            # The board pulls each partial a little, which moves the B fitted to them: on the
            # upright, F2's by 7%.
            assert b == pytest.approx(strings.b(midi, pitch), rel=0.1), midi


def test_odd_strings_play_safely(tmp_path: Path) -> None:
    """Strings no piano has, within the settings' ranges: thick short bars, at the largest B a
    design gives (1), or long thin threads. Each doesn't clip and keeps its partials below the
    Nyquist frequency. The threads play in tune, in equal temperament without the stretch and
    stretch-tuned with it (no octave more than a semitone wide). The bars only play safely: a
    piano's hammer swings a 1 cm bar far for its length, stretching it past what steel could take,
    so by its own design it glides far sharp (step 5.3). Each note is the one with partials that
    starts within a tenth of a second of its key: on the threads' 10 m A0, the strike's wave takes
    16 ms to reach the bridge, and the analysis can see its arrival as an onset of its own. Both
    are tried up to A4: from the treble up they're so tight they give their energy to the board
    (T / L times its give, steps 5.1 and 6.4) within a few hundredths of a second, a thud with no
    pitch to measure; the threads' C8, near 400 kN, falls 30 dB in its first 10 ms."""
    designs: dict[str, dict[str, object]] = {
        "bars": {
            "string.length": [[21, 10]],
            "string.coreDiameter": [[21, 10]],
            "string.woundStrings": 88,
        },
        "threads": {
            "string.length": [[21, 10000]],
            "string.coreDiameter": [[21, 0.1]],
            "string.woundStrings": 0,
        },
    }
    tried = {"bars": [21], "threads": [21, A4]}
    for name, design in designs.items():
        keys = tried[name]
        stretch = stretch_cents(Strings({**presets()["concertGrand"], **design}))
        for stretched in (False, True):
            tuning = {} if stretched else {"tuning.stretch": 0}
            notes = [
                Note(midi, start=2.0 * i, beats=1.5, loudness=plainly(midi))
                for i, midi in enumerate(keys)
            ]
            played = play(notes, tmp_path / f"{name}-{stretched}", toml_values(tuning | design))
            assert float(np.max(np.abs(played.audio.samples))) < 1.0, name
            for i, midi in enumerate(keys):
                report = listened(played, midi, 2.0 * i)
                since = 0.0 if midi in LISTEN_TO else 2.0 * i
                (note,) = [n for n in report.notes if n.partials and since <= n.onset < since + 0.1]
                cents = stretch[midi] if stretched else 0.0
                pitch = equal_temperament(midi) * 2.0 ** (cents / 1200.0)
                heard = note.pitches[0].hz if note.pitches else note.partials[0].hz
                if name == "threads":
                    assert heard == pytest.approx(pitch, rel=1e-4), (name, midi)
                assert all(p.hz < played.audio.rate / 2 for p in note.partials), name


def test_harmonic_strings_sound_as_before(tmp_path: Path) -> None:
    """With an inharmonicity of 0, A1's partials are whole multiples of its pitch, as far as the
    board pulls them (`PARTIAL_CENTS`), and the analysis measures no inharmonicity."""
    a1 = Note(33, start=0.0, beats=1.5, loudness=plainly(33))
    played = play([a1], tmp_path, "[string]\ninharmonicity = 0\n")
    (note,) = played.report.notes
    f0 = note.pitches[0].hz
    apart = [cents_apart(p.hz, round(p.hz / f0) * f0) for p in note.partials]
    assert all(abs(c) <= PARTIAL_CENTS for c in apart), apart
    assert note.pitches[0].inharmonicity == pytest.approx(0.0, abs=1e-6)


def test_the_analysis_names_every_key(tmp_path: Path) -> None:
    """A0 to C8, one after another: each named as itself, stretch-tuned stiff strings and all.
    Every key has a damper here, and each is held until the next is struck: an undamped top key
    still ringing loudly half a second on is named again with the next one, and a bass key's
    release on its own can count as an onset, neither of which is what this checks. The keys go
    up by fifths (round the keyboard), not semitones: the analysis's 85 ms frames can't tell
    neighbouring bass keys' low partials apart, so a semitone step down there may not show as a
    new note. Each key's name is among those the analysis gives its note: a damped key's last
    faint ring, some 40 dB down, can be named with the next, where that one's fundamental is
    weaker than its second partial (G#5's, on the board, step 6.4)."""
    keys = [21 + (7 * i) % 88 for i in range(88)]
    notes = [Note(midi, start=0.5 * i, beats=0.5) for i, midi in enumerate(keys)]
    played = play(notes, tmp_path, "[string]\nhighestDamper = 108\n")
    named = [[p.note for p in n.pitches] for n in played.report.notes]
    assert len(named) == len(keys)
    for midi, names in zip(keys, named, strict=True):
        assert pitch_name(midi) in names, (midi, names)


def pitch_name(midi: int) -> str:
    names = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
    return f"{names[midi % 12]}{midi // 12 - 1}"


@pytest.mark.parametrize("midi", [33, A4, 96])
def test_the_partials_are_as_loud_as_the_strike_leaves_them(midi: int, tmp_path: Path) -> None:
    """A1, A4 and C7: each partial within 1 dB of the level an independent model of the hammer's
    strike leaves it at, faded over the stretch measured at the pace it's measured to die at (the
    board's modes set that, step 6.4), down to 40 dB below the fundamental."""
    played = play([Note(midi, start=0.0, beats=1.5, loudness=plainly(midi))], tmp_path, HAMMER)
    (note,) = listened(played, midi).notes
    length = min(1.0, LISTEN_TO.get(midi, 1.0) - note.onset - 0.02)
    own = own_partials(midi, note.partials, note.pitches[0].hz)
    fundamental = own[1]
    assert fundamental.t60 is not None
    checked = 0
    for number, p in own.items():
        if p.t60 is None:
            continue
        faded = faded_db(p.t60, length) - faded_db(fundamental.t60, length)
        expected = partial_db(midi, number, plainly(midi)) + faded
        if expected > -40.0:
            assert p.db - fundamental.db == pytest.approx(expected, abs=1.0), number
            checked += 1
    assert checked >= (3 if midi == 96 else 6)


def test_a_strike_cant_sound_the_partials_with_a_node_where_it_lands(tmp_path: Path) -> None:
    """A0 struck at 1/8 of its length: the 8th and 16th partials are missing, while their
    neighbours sound. A stiff string's mode shapes are sines, as a flexible one's are. (Set here:
    the built-in strike, fitted in step 7.5, lands a little nearer the end.)"""
    struck = "[hammer]\nstrikePosition = [[21, 0.125]]\n"
    played = play([Note(21, start=0.0, beats=1.5)], tmp_path, HAMMER + struck)
    (note,) = played.report.notes
    numbers = {partial_number(21, p.hz) for p in note.partials}
    assert {7, 9, 15, 17} <= numbers
    assert not {8, 16} & numbers


def test_more_detail_adds_partials_and_changes_nothing_else(tmp_path: Path) -> None:
    """A4 with one mode (a sine) and with every partial: the same pitch and decay, played
    `plainly`, and the same peak at full velocity, where `string.gain` sets it. On harmonic
    strings, whose peak doesn't wander as a stiff string's does."""
    harmonic = "[string]\ninharmonicity = 0\n"
    note = Note(A4, start=0.0, beats=2.0, loudness=plainly(A4))
    sine = play([note], tmp_path / "sine", harmonic + "detail = 1\n")
    rich = play([note], tmp_path / "rich", harmonic)
    loud = Note(A4, start=0.0, beats=2.0)
    loud_sine = play([loud], tmp_path / "loud-sine", harmonic + "detail = 1\n")
    loud_rich = play([loud], tmp_path / "loud-rich", harmonic)
    (one,) = sine.report.notes
    (every,) = rich.report.notes
    assert len(one.partials) == 1
    assert len(every.partials) > 5
    assert every.pitches[0].hz == pytest.approx(one.pitches[0].hz, abs=0.01)
    assert fundamental_of(every).t60 == pytest.approx(fundamental_of(one).t60, rel=0.03)
    assert loud_rich.report.sample_peak_db == pytest.approx(
        loud_sine.report.sample_peak_db, abs=0.3
    )


# --- Partial decay -------------------------------------------------------------------------------


@pytest.mark.parametrize("midi", [33, 45, A4])
def test_each_partial_dies_at_its_own_pace(midi: int, tmp_path: Path) -> None:
    """A1, A2 and A4 held for 3 s: every partial loud enough to measure (within 40 dB of the
    loudest) falls at a pace its losses and a real board can give it (`decays_on_board`), and the
    highest of them falls faster than the fundamental. Not each faster than the one below: the
    board's modes take from some partials more than from their neighbours (step 6.4)."""
    played = play([Note(midi, start=0.0, beats=3.0, loudness=plainly(midi))], tmp_path)
    (note,) = played.report.notes
    loudest = max(p.db for p in note.partials)
    checked = []
    for number, p in sorted(own_partials(midi, note.partials, note.pitches[0].hz).items()):
        if p.db < loudest - 40.0 or p.t60 is None:
            continue
        assert decays_on_board(midi, number, p.t60), (number, p.t60)
        checked.append((number, p.t60))
    assert len(checked) >= 5
    assert checked[0][0] == 1
    assert checked[-1][1] < checked[0][1]


def test_a_re_strike_brightens_a_ringing_note_again(tmp_path: Path) -> None:
    """A2 held 3 s, its high partials faded, then struck again: they are back, the fifth more
    than 10 dB above where it had faded to, and against the fundamental within 2.5 dB of where
    the first strike left it. Not exactly: the hammer meets a string still ringing, and what's
    left of the first strike (its 4th and 5th partials 10 to 17 dB below the new strike's) adds
    to the new one or takes from it."""
    notes = [
        Note(45, start=0.0, beats=3.0, loudness=plainly(45)),
        Note(45, start=3.0, beats=1.0, loudness=plainly(45)),
    ]
    played = play(notes, tmp_path)
    pitch = played.report.notes[0].pitches[0].hz
    # The fifth partial starts each strike the same, measured over the same half second from just
    # after each onset (the board's mode near 110 Hz takes A2's fundamental within about three
    # seconds, so a longer stretch would hear it fainter).
    first = partials(played.audio, 0.02, 0.5)
    faded = partials(played.audio, 2.5, 0.5)
    again = partials(played.audio, 3.02, 0.5)
    by_number = {n: p.db for n, p in own_partials(45, first, pitch).items()}
    before = {n: p.db for n, p in own_partials(45, faded, pitch).items()}
    later = {n: p.db for n, p in own_partials(45, again, pitch).items()}
    assert later[5] > before[5] + 10.0
    assert later[5] - later[1] == pytest.approx(by_number[5] - by_number[1], abs=2.5)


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
        "[string]\nreleaseT60 = 0.4\n",
        pedal=[Pedal(0.0, down=True), Pedal(2.0, down=False)],
        as_midi=as_midi,
    )
    (note,) = played.report.notes
    held, released = note.decay
    assert held_pace(note, held)
    assert released.start == pytest.approx(2.0, abs=0.06)
    assert released.t60 == pytest.approx(0.4, rel=0.05)


# --- The attack (step 4.4): the hammer's strike ---------------------------------------------------


#: MIDI velocities from pianissimo to fortissimo, evenly spaced.
VELOCITIES = [1, 22, 43, 64, 85, 106, 127]

#: The loudest notes at about 1.27 times full scale (see `at_full_scale`), so the softest stay
#: within the analysis's hearing: it misses notes much quieter than -45 dB.
FULL_SCALE = "[string]\ngain = 1.27\n"


@pytest.mark.parametrize("midi", [36, 60, 84])
def test_the_built_in_touch_spans_pianissimo_to_fortissimo_smoothly(
    midi: int, tmp_path: Path
) -> None:
    """C2, middle C and C6, each struck alone at velocities from 1 to 127 through the built-in
    touch. Its hammers fly from 0.25 m/s to 6 m/s, spaced by a constant ratio: pianissimo as Goebl,
    Bresin and Galembo measured it, fortissimo as Boutillon did. A note's peak rises in proportion
    to its hammer's speed on a real piano (Goebl et al., JASA 118(2), 2005), 20 log10(24), about
    28 dB, from the softest to the loudest. The model's felt hardens as it's squashed harder, more
    so in the treble, so its loud notes gain more: wider in the middle and the treble, but rising
    smoothly, step by step, and brighter all the way up. The peak is read from the samples: the
    softest notes are too quiet for the analysis's onsets."""
    peaks = []
    brightness = []
    for velocity in VELOCITIES:
        note = Note(midi, start=0.0, beats=1.0, loudness=velocity / 127.0)
        played = play([note], tmp_path / f"v{velocity}", FULL_SCALE)
        peaks.append(20.0 * math.log10(float(np.max(np.abs(played.audio.samples)))))
        heard = played.report.notes
        if heard and heard[0].attack.brightness:
            brightness.append(heard[0].attack.brightness[0][1])
    steps = np.diff(peaks)
    speeds = 20.0 * math.log10(6.0 / 0.25)
    assert np.all(steps > 0)
    assert speeds < peaks[-1] - peaks[0] < 1.6 * speeds
    # Smooth: no step more than half again the smallest.
    assert steps.max() < 1.5 * steps.min()
    # Brighter as it gets louder, at the velocities the analysis hears (all but the softest few).
    # High up, the soft notes are almost a pure fundamental (brightness 1), so between them it
    # only wavers by the measurement's hundredths.
    assert len(brightness) >= 4
    assert np.all(np.diff(brightness) > -0.01)
    assert brightness[-1] > brightness[0] + 0.05


@pytest.mark.parametrize("midi", [33, 60, 96])
def test_a_faster_hammer_is_louder_and_brighter(midi: int, tmp_path: Path) -> None:
    """A1, middle C and C7 at full velocity and at velocity 64, whose hammer flies at about a fifth
    of the speed (through the built-in touch; quieter, C7 is too soft for the analysis to hear
    against the loud one at full scale): the slower hammer squashes its
    felt less, so it stays on the string longer and the felt is softer where it pushes. The note
    is quieter and darker: its overtones' share of the brightness (above the 1 of a pure
    fundamental) is at least half again as much loud as soft."""
    loud = play([Note(midi, start=0.0, beats=1.0, loudness=1.0)], tmp_path / "loud", FULL_SCALE)
    soft = play(
        [Note(midi, start=0.0, beats=1.0, loudness=64 / 127)], tmp_path / "soft", FULL_SCALE
    )
    assert loud.report.notes[0].peak_db - soft.report.notes[0].peak_db > 6.0
    loud_values = [value for _, value in loud.report.notes[0].attack.brightness]
    soft_values = [value for _, value in soft.report.notes[0].attack.brightness]
    assert len(loud_values) > 0
    assert len(soft_values) > 0
    assert loud_values[0] - 1.0 > 1.5 * (soft_values[0] - 1.0)
    # High partials die faster than the fundamental (step 2.2), so the tone darkens as it rings.
    assert loud_values[-1] <= loud_values[0]


# --- Unisons (step 5.2): a key's strings, coupled through the bridge -----------------------------


#: A grand's notes as Martin measured them: how fast each falls at first and once it has bent,
#: in dB/s (Martin, "Decay rates of piano tones", JASA 19(4), 1947, charted as T60s in Burred,
#: "The acoustics of the piano", 2004, fig. 5.12, and read off the chart): about F2 and F3.
MARTIN = {41: (8.3, 2.7), 53: (13.0, 3.8)}


def _slope(played: Played, start: float, end: float) -> float:
    """How fast the render's level falls from `start` to `end` seconds, in dB/s: a straight line
    through it, which averages out the slow beats of a key's strings drifting apart."""
    curve = played.report.level
    inside = (curve.times >= start) & (curve.times <= end)
    return -float(np.polyfit(curve.times[inside], curve.db[inside], 1)[0])


@pytest.mark.parametrize("midi", list(MARTIN))
def test_a_struck_unison_falls_fast_then_rings_on(midi: int, tmp_path: Path) -> None:
    """Held, a three-string note falls fast while its strings move together, then rings on once
    they've drifted apart, as Martin measured: each within a factor of two of his (his piano isn't
    ours, and the chart is read by eye). Weinreich found the bend about 20 dB down ("The coupled
    motions of piano strings", Scientific American 240(1), 1979); how deep follows how much the
    board takes from the strings moving together before they drift apart, so its give at the
    note, which is uneven (step 6.4): F2's fundamental meets the board between its modes, and
    bends only 6 to 9 dB down, F3 about 12 (the owner's choice: the board as it is). Here, at
    least 6 dB down by 1.5 s. One string alone has no bend: its pace changes far less, only as its
    higher partials, which the board takes more from, die first."""
    unison = play([Note(midi, start=0.0, beats=8.0)], tmp_path / "unison", unisons=True)
    first, after = _slope(unison, 0.05, 0.5), _slope(unison, 2.0, 7.5)
    measured_first, measured_after = MARTIN[midi]
    assert measured_first / 2.0 < first < measured_first * 2.0
    assert measured_after / 2.0 < after < measured_after * 2.0
    assert first > 3.0 * after
    curve = unison.report.level
    bent = float(curve.db[int(np.argmin(np.abs(curve.times - 1.5)))])
    assert -30.0 < bent - unison.report.notes[0].peak_db < -6.0
    alone = play([Note(midi, start=0.0, beats=8.0)], tmp_path / "alone")
    alone_bend = _slope(alone, 0.05, 0.5) / _slope(alone, 2.0, 7.5)
    assert alone_bend < (first / after) / 2.0


def test_a_detuned_unison_beats_and_a_perfect_one_doesnt(tmp_path: Path) -> None:
    """A4's three strings tuned 8 cents apart on average (honky-tonk) beat at the difference
    between two of them; tuned alike, they don't beat at all. Each string's offset is drawn for
    the key (step 9.1, `unisonOffsets`): A4's are 0.90, -8.37 and 5.58 cents, so the pairs beat
    at 2.35, 1.19 and 3.54 Hz. With one partial a string, the render's level is the
    fundamental's, measured whole: beats this deep can look like a new note to the onset
    finder."""
    offsets = (0.90, -8.37, 5.58)
    pairs = [
        440.0 * abs(2.0 ** (a / 1200.0) - 2.0 ** (b / 1200.0))
        for i, a in enumerate(offsets)
        for b in offsets[i + 1 :]
    ]

    def beat(detune: float, folder: str) -> float | None:
        played = play(
            [Note(A4, start=0.0, beats=6.0)],
            tmp_path / folder,
            f"[string]\nunisonDetune = [[21, {detune}]]\ndetail = 1\n",
            unisons=True,
        )
        curve = played.report.level
        return beats(curve, decay(curve, 0.0, 6.0, max_stages=1))

    honky_tonk = beat(8.0, "honky")
    assert honky_tonk is not None
    assert min(abs(honky_tonk - pair) for pair in pairs) < 0.1
    assert beat(0.01, "perfect") is None


# --- Stretching strings (step 5.3) ---------------------------------------------------------------


def _fundamental_hz(played: Played, midi: int, start: float, length: float) -> float:
    found = partials(played.audio, start, length)
    return min(found, key=lambda p: abs(p.hz - tuned(midi))).hz


@pytest.mark.parametrize("midi", [28, 45])
def test_a_loud_note_glides_down_and_a_soft_one_doesnt(midi: int, tmp_path: Path) -> None:
    """E1 and A2 held 4 s: played at full velocity, the string stretches as it swings, so its
    first half second sounds sharp of a second from 1.5 s on, by half a cent or more but not ten;
    played `plainly`, by under a tenth of a cent. Not later: the board's mode near 110 Hz takes
    A2's fundamental within about three seconds (step 6.4)."""
    for loudness, least, most in [(1.0, 0.5, 10.0), (plainly(midi), 0.0, 0.1)]:
        played = play([Note(midi, 0.0, 4.0, loudness=loudness)], tmp_path / f"{loudness}")
        early = _fundamental_hz(played, midi, 0.05, 0.5)
        late = _fundamental_hz(played, midi, 1.5, 1.0)
        glide = 1200.0 * math.log2(early / late)
        assert least < glide < most, (loudness, glide)


@pytest.mark.parametrize("midi", [28, 33])
def test_phantom_partials_sound_at_sums_and_grow_faster_than_the_note(
    midi: int, tmp_path: Path
) -> None:
    """E1 and A1: a phantom partial at the sum of the 6th and 7th, beside the string's own 13th.
    Played `plainly` it's over 15 dB below the 13th; from there to full velocity it grows more
    than one and a half times as many dB as the fundamental does (a product of two partials, it
    grows twice as fast). It sounds within 0.3% of the sum of the two as they sound, which the
    board pulls a little (step 6.4)."""
    levels = {}
    for loudness in (plainly(midi), 1.0):
        played = play([Note(midi, 0.0, 1.5, loudness=loudness)], tmp_path / f"{loudness}")
        found = partials(played.audio, 0.02, 1.0)
        own = own_partials(midi, found, tuned(midi))
        hz = own[6].hz + own[7].hz
        (phantom,) = [p for p in found if abs(p.hz / hz - 1.0) < 0.003 and p not in own.values()]
        levels[loudness] = (phantom.db, own[1].db, own[13].db)
    soft, loud = levels[plainly(midi)], levels[1.0]
    assert soft[0] < soft[2] - 15.0
    assert loud[0] - soft[0] > 1.5 * (loud[1] - soft[1])
