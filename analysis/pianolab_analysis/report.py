"""A whole render measured note by note: what `piano-lab-analyze` prints."""

from dataclasses import dataclass, replace

import numpy as np

from .attack import Attack, measure_attack
from .audio import Audio
from .knock import Knock, measure_knock
from .measure import (
    LEVEL_WINDOW,
    DecayStage,
    Level,
    Partial,
    Pitch,
    beats,
    decay,
    level,
    onsets,
    partial_level,
    partials,
    pitches,
)

#: Partials are measured from this long after a note starts, past its attack.
SETTLE = 0.02
#: ...over at most this long.
LISTEN = 1.0
#: At most this many partials are reported per note: the loudest, listed lowest first.
MOST_PARTIALS = 40
#: A partial that changed this much more than the ringing ones, in dB, was struck anew.
REGROWN_DB = 6.0


@dataclass(frozen=True)
class Note:
    """One onset and what sounds until the next: a single note or a chord."""

    onset: float
    end: float
    pitches: list[Pitch]
    partials: list[Partial]
    peak_db: float
    decay: list[DecayStage]
    attack: Attack
    knock: Knock
    #: Each ear's level over the note's first `LISTEN` seconds, as a sine of the same power reads.
    left_db: float
    right_db: float


@dataclass(frozen=True)
class Report:
    """A render, measured: its overall figures, its level curve and each note."""

    duration: float
    rate: int
    sample_peak_db: float
    level: Level
    notes: list[Note]


def _started(found: list[Partial], before: list[Partial]) -> list[Partial]:
    """The partials in `found` that started with this note: nothing sounded at their frequency
    `before`, or they changed clearly more than the ringing partials did. Ringing partials only
    fade, so one that faded far less than the rest (or grew) was struck anew: a new note on an
    overtone of one still ringing."""

    def earlier(partial: Partial) -> Partial | None:
        near = max(0.5, partial.hz * 0.001)
        matches = [p for p in before if abs(p.hz - partial.hz) <= near]
        return max(matches, key=lambda p: p.db) if matches else None

    pairs = [(partial, earlier(partial)) for partial in found]
    changes = [now.db - then.db for now, then in pairs if then is not None]
    fading = min(0.0, float(np.median(changes))) if changes else 0.0
    return [now for now, then in pairs if then is None or now.db - then.db > fading + REGROWN_DB]


def _note(audio: Audio, curve: Level, onset: float, end: float, previous: float) -> Note:
    """Measures one note. Its pitches come from the partials it started, not those still ringing
    from before (since the `previous` onset), so a chord over a held bass note is named for
    itself. Before and after are measured over equally long stretches, at most `LISTEN`, so
    partials only a few hertz apart stay apart."""
    length = min(LISTEN, end - onset - SETTLE, onset - previous - SETTLE)
    found = _partials(audio, onset + SETTLE, min(LISTEN, end - onset - SETTLE))
    before = _partials(audio, onset - length, length)
    started = _started(found, before)
    loudest = sorted(found, key=lambda p: p.db, reverse=True)[:MOST_PARTIALS]
    named = pitches(started or found)
    # The level is measured over 50 ms windows: those reaching into the next note aren't this one's.
    settled = max(onset, end - LEVEL_WINDOW / 2)
    inside = (curve.times >= onset) & (curve.times <= settled)
    return Note(
        onset=onset,
        end=end,
        pitches=named,
        partials=[
            _with_decay(audio, p, found, onset, end) for p in sorted(loudest, key=lambda p: p.hz)
        ],
        peak_db=float(curve.db[inside].max()) if inside.any() else float("-inf"),
        decay=decay(curve, onset, settled),
        attack=measure_attack(audio, onset, end, named[0].hz if named else None),
        knock=measure_knock(
            audio, onset, end, [p.hz for p in sorted([*found, *before], key=lambda p: -p.db)]
        ),
        left_db=_ear_db(audio.ears[0], audio.rate, onset, end),
        right_db=_ear_db(audio.ears[1], audio.rate, onset, end),
    )


def _ear_db(samples: np.ndarray, rate: int, onset: float, end: float) -> float:
    """The level of one ear's `samples` from `onset` for `LISTEN` seconds, at most to `end`."""
    piece = samples[round(onset * rate) : round(min(end, onset + LISTEN) * rate)]
    power = 2.0 * float(np.mean(piece**2)) if len(piece) > 0 else 0.0
    return 10.0 * float(np.log10(power)) if power > 0.0 else float("-inf")


def _with_decay(
    audio: Audio, partial: Partial, found: list[Partial], onset: float, end: float
) -> Partial:
    """`partial` with its own decay measured over the note: the T60 of its first stage (while
    held), or None when it holds steady or is too short to measure, and how often it beats. Its
    level is measured over windows that keep out its nearest neighbour among `found`, but at most a
    quarter of the note long, so a stray peak close by can't leave it unmeasured."""
    nearest = min((abs(p.hz - partial.hz) for p in found if p.hz != partial.hz), default=partial.hz)
    spacing = max(nearest, 4.5 * 4 / (end - onset))
    curve = partial_level(audio, partial.hz, onset, end, spacing=spacing)
    stages = decay(curve, onset, end)
    return replace(partial, t60=stages[0].t60 if stages else None, beat_hz=beats(curve, stages))


def analyse(audio: Audio) -> Report:
    """Measures every note in `audio`. Each lasts until the next onset, or the end."""
    curve = level(audio)
    starts = onsets(audio)
    ends = [*starts[1:], audio.duration] if starts else []
    peak = float(np.abs(audio.samples).max()) if len(audio.samples) > 0 else 0.0
    return Report(
        duration=audio.duration,
        rate=audio.rate,
        sample_peak_db=20.0 * float(np.log10(peak)) if peak > 0 else float("-inf"),
        level=curve,
        notes=_notes(audio, curve, starts, ends),
    )


def _notes(audio: Audio, curve: Level, starts: list[float], ends: list[float]) -> list[Note]:
    previous = [-LISTEN, *starts[:-1]] if starts else []
    return [
        _note(audio, curve, start, end, before)
        for start, end, before in zip(starts, ends, previous, strict=True)
    ]


def _partials(audio: Audio, start: float, length: float) -> list[Partial]:
    return partials(audio, start, length) if start >= 0 and length >= 0.05 else []


def _number(value: float, places: int) -> float | None:
    """JSON has no infinities: silence is null."""
    return round(value, places) if np.isfinite(value) else None


def _significant(value: float | None, figures: int) -> float | None:
    return None if value is None else float(f"{value:.{figures}g}")


def to_json(report: Report) -> dict[str, object]:
    """The report as plain JSON values, rounded to what's meaningful."""
    return {
        "duration": round(report.duration, 4),
        "sampleRate": report.rate,
        "samplePeakDb": _number(report.sample_peak_db, 2),
        "notes": [
            {
                "onset": round(note.onset, 4),
                "end": round(note.end, 4),
                "pitches": [
                    {
                        "hz": round(p.hz, 3),
                        "note": p.note,
                        "cents": round(p.cents, 1) + 0.0,  # + 0.0 turns -0.0 into 0.0
                        # To 3 significant figures: B runs from about 1e-5 to a few hundredths.
                        "inharmonicity": _significant(p.inharmonicity, 3),
                    }
                    for p in note.pitches
                ],
                "peakDb": _number(note.peak_db, 2),
                "decay": [
                    {
                        "from": round(stage.start, 3),
                        "to": round(stage.end, 3),
                        "fromDb": round(stage.start_db, 2),
                        "dbPerSecond": round(stage.db_per_s, 2),
                        "t60": None if stage.t60 is None else round(stage.t60, 3),
                    }
                    for stage in note.decay
                ],
                "attack": {
                    "riseTime": None if note.attack.rise is None else round(note.attack.rise, 4),
                    "brightness": [[at, round(value, 3)] for at, value in note.attack.brightness],
                },
                "knock": {
                    "db": round(note.knock.db, 2),
                    "centroidHz": None
                    if note.knock.centroid_hz is None
                    else round(note.knock.centroid_hz, 1),
                },
                "leftDb": _number(note.left_db, 2),
                "rightDb": _number(note.right_db, 2),
                "partials": [
                    {
                        "hz": round(p.hz, 3),
                        "db": round(p.db, 2),
                        "t60": None if p.t60 is None else round(p.t60, 3),
                        "beatHz": None if p.beat_hz is None else round(p.beat_hz, 3),
                    }
                    for p in note.partials
                ],
            }
            for note in report.notes
        ],
    }
