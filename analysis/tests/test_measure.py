"""The measurements, checked on synthetic sounds whose answers are known exactly."""

import math
from collections.abc import Sequence
from pathlib import Path

import numpy as np
import pytest
from scipy.io import wavfile

from pianolab_analysis.audio import Audio, Samples, read_wav
from pianolab_analysis.measure import (
    beats,
    decay,
    level,
    name_pitch,
    onsets,
    partial_level,
    partial_ratio,
    partials,
    pitches,
)

RATE = 48_000
#: How close an onset is found: within 5 ms, late rather than early.
ONSET_MS = 0.005


def tone(
    parts: Sequence[tuple[float, float]],
    *,
    seconds: float,
    start: float = 0.0,
    t60: float | None = None,
    release: tuple[float, float] | None = None,
) -> Samples:
    """A sum of sines, `parts` as (hertz, amplitude), starting at `start`. It decays with `t60` if
    given, and from `release[0]` seconds after starting it decays with T60 `release[1]`."""
    total = round(seconds * RATE)
    t = np.arange(total) / RATE - start
    sound = sum(amplitude * np.sin(2 * np.pi * hz * t) for hz, amplitude in parts)
    envelope = np.ones(total)
    if t60 is not None:
        envelope *= np.exp(-math.log(1000) * np.maximum(t, 0) / t60)
    if release is not None:
        at, release_t60 = release
        envelope *= np.exp(-math.log(1000) * np.maximum(t - at, 0) / release_t60)
    result: Samples = np.where(t >= 0, sound * envelope, 0.0)
    return result


def audio(samples: Samples) -> Audio:
    return Audio(samples=samples, rate=RATE)


def db(amplitude: float) -> float:
    return 20 * math.log10(amplitude)


class TestLevel:
    def test_a_sine_measures_its_amplitude(self) -> None:
        curve = level(audio(tone([(440, 0.25)], seconds=1)))
        middle = curve.db[(curve.times > 0.1) & (curve.times < 0.9)]
        assert middle == pytest.approx(db(0.25), abs=0.05)

    def test_a0_ripples_by_well_under_a_decibel(self) -> None:
        curve = level(audio(tone([(27.5, 0.25)], seconds=1)))
        middle = curve.db[(curve.times > 0.1) & (curve.times < 0.9)]
        assert middle.max() - middle.min() < 0.5
        assert float(np.mean(middle)) == pytest.approx(db(0.25), abs=0.2)

    def test_silence_is_the_floor(self) -> None:
        curve = level(audio(np.zeros(RATE)))
        assert (curve.db <= -120).all()


class TestOnsets:
    def test_finds_each_note_to_within_5_ms(self) -> None:
        starts = [0.1, 0.55, 0.8, 1.2]
        notes = [
            tone([(hz, 0.2)], seconds=2, start=at, t60=1.0)
            for hz, at in zip([220, 330, 523.25, 110], starts, strict=True)
        ]
        found = onsets(audio(np.sum(notes, axis=0)))
        assert len(found) == len(starts)
        for got, want in zip(found, starts, strict=True):
            assert got == pytest.approx(want, abs=ONSET_MS)

    def test_a_chord_is_one_onset(self) -> None:
        chord = tone([(261.63, 0.1), (329.63, 0.1), (392.0, 0.1)], seconds=1, start=0.25)
        assert onsets(audio(chord)) == [pytest.approx(0.25, abs=ONSET_MS)]

    def test_a_quiet_note_over_a_loud_one_is_found(self) -> None:
        loud = tone([(110, 0.5)], seconds=2, start=0.1, t60=8.0)
        quiet = tone([(880, 0.02)], seconds=2, start=1.0, t60=1.0)
        found = onsets(audio(loud + quiet))
        assert found == [pytest.approx(0.1, abs=ONSET_MS), pytest.approx(1.0, abs=ONSET_MS)]

    def test_a_held_bass_note_is_one_onset(self) -> None:
        a0 = tone([(27.5 * n, 0.2 / n) for n in range(1, 9)], seconds=3, start=0.2, t60=10.0)
        assert onsets(audio(a0)) == [pytest.approx(0.2, abs=ONSET_MS)]

    def test_is_never_early(self) -> None:
        for start in [0.1, 0.3337, 0.71]:
            (found,) = onsets(audio(tone([(330, 0.2)], seconds=1, start=start)))
            assert found >= start

    def test_a_note_at_the_very_start_is_found(self) -> None:
        assert onsets(audio(tone([(440, 0.2)], seconds=1))) == [pytest.approx(0.0, abs=ONSET_MS)]

    def test_silence_has_none(self) -> None:
        assert onsets(audio(np.zeros(RATE))) == []


class TestPartials:
    def test_measures_frequency_and_amplitude_between_bins(self) -> None:
        parts = [(220.3, 0.5), (440.7, 0.25), (661.1, 0.1)]
        found = partials(audio(tone(parts, seconds=1)), start=0, length=1)
        assert [p.hz for p in found] == pytest.approx([hz for hz, _ in parts], abs=0.01)
        assert [p.db for p in found] == pytest.approx([db(a) for _, a in parts], abs=0.1)

    def test_keeps_only_partials_within_the_range(self) -> None:
        sound = tone([(440, 0.5), (880, 0.5 * 10 ** (-70 / 20))], seconds=1)
        assert [p.hz for p in partials(audio(sound), 0, 1)] == pytest.approx([440], abs=0.01)

    def test_resolves_a0s_harmonics(self) -> None:
        a0 = [(27.5 * n, 0.2 / n) for n in range(1, 6)]
        found = partials(audio(tone(a0, seconds=1)), 0, 1)
        assert [p.hz for p in found] == pytest.approx([hz for hz, _ in a0], abs=0.01)

    def test_a_decaying_note_still_measures_its_frequency(self) -> None:
        sound = tone([(440, 0.25)], seconds=1, t60=0.5)
        found = partials(audio(sound), 0, 1)
        assert [p.hz for p in found] == pytest.approx([440], abs=0.05)

    def test_silence_has_none(self) -> None:
        assert partials(audio(np.zeros(RATE)), 0, 1) == []


class TestPitch:
    def test_names_notes(self) -> None:
        assert name_pitch(440.0).note == "A4"
        assert name_pitch(27.5).note == "A0"
        assert name_pitch(4186.01).note == "C8"
        assert name_pitch(261.6256).note == "C4"
        sharp = name_pitch(440.0 * 2 ** (10 / 1200))
        assert sharp.note == "A4"
        assert sharp.cents == pytest.approx(10.0, abs=1e-9)

    def test_a_harmonic_tone_is_one_pitch(self) -> None:
        note = [(110 * n, 0.3 / n) for n in range(1, 9)]
        found = pitches(partials(audio(tone(note, seconds=1)), 0, 1))
        assert [p.note for p in found] == ["A2"]
        assert found[0].hz == pytest.approx(110, abs=0.01)

    def test_a_chord_is_its_notes(self) -> None:
        chord = [(261.63, 0.1), (329.63, 0.1), (392.0, 0.1)]
        found = pitches(partials(audio(tone(chord, seconds=1)), 0, 1))
        assert [p.note for p in found] == ["C4", "E4", "G4"]

    def test_a_faint_resonance_under_a_note_takes_none_of_its_partials(self) -> None:
        """A dark A4, three partials, over two faint low resonances (a board's lowest modes): the
        resonances aren't named, and A4 still is, its partials not taken as their overtones."""
        note = [(82.4, 0.0001), (108.3, 0.0001), (440.0, 0.003), (880.0, 0.004), (1320.0, 0.0015)]
        found = pitches(partials(audio(tone(note, seconds=1)), 0, 1))
        assert [p.note for p in found] == ["A4"]

    def test_a_harmonic_tone_has_no_inharmonicity(self) -> None:
        note = [(110 * n, 0.3 / n) for n in range(1, 9)]
        (found,) = pitches(partials(audio(tone(note, seconds=1)), 0, 1))
        assert found.inharmonicity == pytest.approx(0.0, abs=1e-6)

    @pytest.mark.parametrize(
        ("hz", "b", "count", "name"),
        [(27.5, 1.5e-4, 40, "A0"), (261.63, 3e-4, 20, "C4"), (2093.0, 0.01, 8, "C7")],
    )
    def test_a_stiff_string_is_one_pitch_with_its_inharmonicity(
        self, hz: float, b: float, count: int, name: str
    ) -> None:
        """A0, middle C and C7 with a stiff string's partials, n sqrt((1 + B n^2) / (1 + B)) times
        the first: one pitch, its B measured to 2%."""
        note = [(hz * float(partial_ratio(n, b)), 0.3 / n) for n in range(1, count + 1)]
        note = [(f, a) for f, a in note if f < RATE / 2]
        (found,) = pitches(partials(audio(tone(note, seconds=1)), 0, 1))
        assert found.note == name
        assert found.hz == pytest.approx(hz, abs=0.01)
        assert found.inharmonicity == pytest.approx(b, rel=0.02)

    def test_high_partials_are_numbered_from_the_low_ones(self) -> None:
        """A0 as a concert grand's bass string sounds struck hard at 1/8 of its length: 64
        partials but every 8th, as loud as the strike position lets them be, and a B of 5.5e-5.
        Its high partials would also fit a smaller B, each numbered one higher; the low ones say
        which is right."""
        b = 5.5e-5
        note = [
            (27.36 * float(partial_ratio(n, b)), 0.01 * abs(math.sin(n * math.pi / 8)))
            for n in range(1, 65)
            if n % 8
        ]
        (found,) = pitches(partials(audio(tone(note, seconds=1)), 0, 1))
        assert found.note == "A0"
        assert found.inharmonicity == pytest.approx(b, rel=0.02)

    def test_phantom_partials_dont_move_the_inharmonicity(self) -> None:
        """A1 played hard: 30 stiff partials, and beside each odd one from the 5th up a phantom
        at the sum of the two below it, far weaker and a little flat of it. Each partial number
        is the stronger peak, so B is still measured to 2%."""
        b = 1e-4
        f0 = 55.0
        note = [(f0 * float(partial_ratio(n, b)), 0.3 / n) for n in range(1, 31)]
        phantoms = [
            (f0 * float(partial_ratio(m, b) + partial_ratio(m + 1, b)), 0.03 / m)
            for m in range(2, 15)
        ]
        (found,) = pitches(partials(audio(tone(note + phantoms, seconds=1)), 0, 1))
        assert found.note == "A1"
        assert found.inharmonicity == pytest.approx(b, rel=0.02)

    def test_a_stiff_chord_is_its_notes(self) -> None:
        """C4, E4 and G4, each with six stiff partials."""
        chord = [
            (f0 * float(partial_ratio(n, 3e-4)), 0.1 / n)
            for f0 in (261.63, 329.63, 392.0)
            for n in range(1, 7)
        ]
        found = pitches(partials(audio(tone(chord, seconds=1)), 0, 1))
        assert [p.note for p in found] == ["C4", "E4", "G4"]

    def test_one_overtone_is_too_few_to_measure_inharmonicity(self) -> None:
        (found,) = pitches(partials(audio(tone([(440, 0.3), (880, 0.1)], seconds=1)), 0, 1))
        assert found.note == "A4"
        assert found.inharmonicity is None


class TestDecay:
    def test_measures_t60(self) -> None:
        for t60 in [0.5, 2.0, 20.0]:
            sound = tone([(220, 0.25)], seconds=4, start=0.1, t60=t60)
            stages = decay(level(audio(sound)), 0, 4)
            assert len(stages) == 1
            assert stages[0].t60 == pytest.approx(t60, rel=0.02)

    def test_a_held_sound_is_sustained(self) -> None:
        stages = decay(level(audio(tone([(440, 0.25)], seconds=2))), 0, 2)
        assert len(stages) == 1
        assert stages[0].t60 is None

    def test_a_held_note_then_its_release_are_two_stages(self) -> None:
        sound = tone([(440, 0.25)], seconds=3, start=0.1, t60=10.0, release=(1.0, 0.25))
        held, released = decay(level(audio(sound)), 0, 3)
        assert held.t60 == pytest.approx(10.0, rel=0.05)
        assert released.t60 == pytest.approx(0.25, rel=0.05)
        assert released.start == pytest.approx(1.1, abs=0.03)

    def test_a_double_decay_then_its_release_are_three_stages(self) -> None:
        # A piano's double decay: a loud part that dies fast (T60 1 s) over a quiet one that rings
        # on (T60 10 s, 40 dB down), then the damper (T60 0.25 s) at 3 s.
        t = np.arange(4 * RATE) / RATE
        envelope = 0.25 * np.exp(-math.log(1000) * t) + 0.25 * 10 ** (-40 / 20) * np.exp(
            -math.log(1000) * t / 10
        )
        envelope *= np.exp(-math.log(1000) * np.maximum(t - 3.0, 0) / 0.25)
        sound = envelope * np.sin(2 * np.pi * 440 * t)
        first, after, released = decay(level(audio(sound)), 0, 4)
        # The bend blurs the end of the first line, which comes out a little slower.
        assert first.t60 == pytest.approx(1.0, rel=0.2)
        assert after.t60 == pytest.approx(10.0, rel=0.2)
        assert released.start == pytest.approx(3.0, abs=0.05)
        assert released.t60 == pytest.approx(0.25, rel=0.1)

    def test_silence_has_none(self) -> None:
        assert decay(level(audio(np.zeros(RATE))), 0, 1) == []


class TestBeats:
    def test_two_strings_apart_beat_at_their_difference(self) -> None:
        for apart in [0.5, 2.0, 5.0]:
            sound = tone([(440, 0.1), (440 + apart, 0.1)], seconds=6, t60=6.0)
            curve = partial_level(audio(sound), 440, 0, 6, spacing=440)
            assert beats(curve, decay(curve, 0, 6)) == pytest.approx(apart, rel=0.05)

    def test_one_string_doesnt_beat(self) -> None:
        curve = partial_level(audio(tone([(440, 0.2)], seconds=4, t60=3.0)), 440, 0, 4, spacing=440)
        assert beats(curve, decay(curve, 0, 4)) is None

    def test_beats_too_slow_to_show_arent_measured(self) -> None:
        sound = tone([(440, 0.1), (440.1, 0.1)], seconds=3)
        curve = partial_level(audio(sound), 440, 0, 3, spacing=440)
        assert beats(curve, decay(curve, 0, 3)) is None


class TestPartialDecay:
    @staticmethod
    def partials_decaying(parts: Sequence[tuple[float, float, float]], seconds: float) -> Samples:
        """A sum of sines, `parts` as (hertz, amplitude, T60), each decaying at its own pace."""
        t = np.arange(round(seconds * RATE)) / RATE
        result: Samples = np.zeros(len(t))
        for hz, amplitude, t60 in parts:
            result += amplitude * np.exp(-math.log(1000) * t / t60) * np.sin(2 * np.pi * hz * t)
        return result

    def test_measures_each_partials_own_t60(self) -> None:
        """A2 and its next two partials, each dying at its own pace, the faster ones quieter."""
        parts = [(110.0, 0.25, 6.0), (220.0, 0.1, 3.0), (330.0, 0.02, 1.0)]
        sound = audio(self.partials_decaying(parts, seconds=4))
        for hz, _, t60 in parts:
            stages = decay(partial_level(sound, hz, 0, 4, spacing=110.0), 0, 4)
            assert len(stages) == 1
            assert stages[0].t60 == pytest.approx(t60, rel=0.02), hz

    def test_a_louder_neighbour_doesnt_leak_in(self) -> None:
        """A quiet partial dying fast between two loud, slow ones is still measured to -60 dB."""
        parts = [(55.0, 0.25, 20.0), (110.0, 0.005, 0.5), (165.0, 0.25, 20.0)]
        sound = audio(self.partials_decaying(parts, seconds=2))
        stages = decay(partial_level(sound, 110.0, 0, 2, spacing=55.0), 0, 2)
        assert stages[0].t60 == pytest.approx(0.5, rel=0.03)
        assert stages[0].end - stages[0].start > 0.4

    def test_a_steady_partial_has_no_t60(self) -> None:
        sound = audio(tone([(440, 0.25)], seconds=2))
        stages = decay(partial_level(sound, 440.0, 0, 2, spacing=440.0), 0, 2)
        assert stages[0].t60 is None


class TestReading:
    def test_reads_float_and_integer_wavs_at_the_same_scale(self, tmp_path: Path) -> None:
        sound = tone([(440, 0.5)], seconds=0.1)
        wavfile.write(tmp_path / "float.wav", RATE, sound.astype(np.float32))
        wavfile.write(tmp_path / "int16.wav", RATE, np.round(sound * 32767).astype(np.int16))
        for name in ["float.wav", "int16.wav"]:
            got = read_wav(tmp_path / name)
            assert got.rate == RATE
            assert got.samples == pytest.approx(sound, abs=1e-4)

    def test_measures_the_ears_sum_and_keeps_each(self, tmp_path: Path) -> None:
        left = tone([(440, 0.5)], seconds=0.1)
        stereo = np.stack([left, np.zeros_like(left)], axis=1).astype(np.float32)
        wavfile.write(tmp_path / "stereo.wav", RATE, stereo)
        got = read_wav(tmp_path / "stereo.wav")
        assert got.samples == pytest.approx(left / 2, abs=1e-6)
        assert got.ears[0] == pytest.approx(left, abs=1e-6)
        assert not np.any(got.ears[1])

    def test_a_mono_file_is_heard_alike_in_both_ears(self, tmp_path: Path) -> None:
        sound = tone([(440, 0.5)], seconds=0.1)
        wavfile.write(tmp_path / "mono.wav", RATE, sound.astype(np.float32))
        got = read_wav(tmp_path / "mono.wav")
        assert got.ears[0] == pytest.approx(sound, abs=1e-6)
        assert got.ears[1] == pytest.approx(sound, abs=1e-6)
