"""Our piano measured beside real ones (step 7.1): the same notes, at the same loudnesses, measured
the same way. `piano-lab-compare` renders the compared notes with piano-lab's built-in settings,
measures them and the references, and reports where ours falls outside the references' spread.
See docs/rendering.md.

Each note is measured from its onset: each partial's level against the fundamental's (its
balance), how bright it is (its spectral centroid against its fundamental) just after the strike
and a second on, each partial's decay over its first three seconds, how loud its first second is
against middle C's at the same loudness, and, heard by two ears, how far it leans to one side.
Levels are compared as differences only: each recording's microphones set its own absolute level.

Beside them, `piano-lab losses` takes every key's partials apart (step 7.3): what each loses to the
air, its steel, its heat and the bridge, and struck as a unison. The report sets the compared
notes' beside the decay measured on them.
"""

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
from collections.abc import Iterable
from dataclasses import asdict, dataclass, field
from pathlib import Path

import numpy as np
from scipy.signal.windows import blackmanharris

from .audio import Audio, read_wav
from .measure import onsets, partial_level, partials
from .references import (
    CLOSE,
    COMPARED,
    LOUDNESSES,
    SOURCES,
    VELOCITIES,
    default_cache,
    find,
    load,
    note_name,
)

#: The partials' balance is measured over this stretch after the onset, in seconds.
BALANCE_FROM, BALANCE_TO = 0.05, 0.35
#: Brightness just after the strike, and a second on.
EARLY_FROM, EARLY_TO = 0.02, 0.12
LATE_FROM, LATE_TO = 1.0, 1.1
#: Each partial's decay is measured over its first three seconds, from here (step 9.2): long
#: enough to hold a unison's beats in its upper partials several times over, so where the beats
#: fall doesn't set the rate.
DECAY_FROM, DECAY_TO = 0.1, 3.1
#: Before the fit, the partial's level is averaged as power over this long, in seconds, which
#: smooths the beats away.
DECAY_SMOOTHING = 0.5
#: The fit stops where the partial comes within this of the recording's noise there, in dB, and
#: needs at least this long, in seconds, to give a rate.
DECAY_ABOVE_NOISE_DB = 10.0
DECAY_SHORTEST = 1.0
#: The noise is measured over this long, before the note and at the recording's end, in seconds.
NOISE_SPAN = 1.0
#: The most partials measured, and the highest frequency (bitKlavier's are clean up to here).
MOST_PARTIALS = 10
HIGHEST_HZ = 10_000.0
#: A partial's decay is measured only if it starts within this of the loudest partial.
DECAY_RANGE_DB = 45.0
#: The fundamental is looked for within this of equal temperament (a piano's stretch is less).
PITCH_CENTS = 50.0

#: How much wider than the references' spread ours may land and still pass: levels and decay
#: rates in decibels (and dB/s, as a share of the rate), brightness as a ratio.
MARGIN_DB = 3.0
MARGIN_RATIO = 1.2
MARGIN_RATE = 0.3

#: Ours is rendered note by note, this far apart and held this long, in seconds.
SPACING = 4.5
HELD = 3.5


@dataclass(frozen=True)
class Measures:
    """One note, measured. Missing values are None: a partial not found, or too faint."""

    hz: float
    balance: dict[int, float] = field(default_factory=dict)
    brightness_early: float | None = None
    brightness_late: float | None = None
    decay: dict[int, float] = field(default_factory=dict)
    lean_db: float | None = None
    level_db: float | None = None


def _equal_tempered(midi: int) -> float:
    return float(440.0 * 2.0 ** ((midi - 69) / 12.0))


def _centroid(audio: Audio, start: float, end: float, hz: float) -> float | None:
    """The spectral centroid from half the fundamental up to 20 kHz, over the fundamental."""
    first = max(0, round(start * audio.rate))
    piece = audio.samples[first : round(end * audio.rate)]
    if len(piece) < 64:
        return None
    window = blackmanharris(len(piece), sym=False)
    power = np.abs(np.fft.rfft(piece * window)) ** 2
    freqs = np.fft.rfftfreq(len(piece), 1.0 / audio.rate)
    inside = (freqs >= hz / 2.0) & (freqs <= min(20_000.0, audio.rate / 2.0))
    total = float(power[inside].sum())
    if total <= 0.0:
        return None
    return float((freqs[inside] * power[inside]).sum() / total) / hz


def _find_partials(audio: Audio, midi: int, onset: float) -> list[tuple[int, float, float]]:
    """The note's partials as (number, hertz, dB), found in order up its series: each the
    strongest peak near where the spacing of those below puts it."""
    found = partials(audio, onset + BALANCE_FROM, BALANCE_TO - BALANCE_FROM, range_db=80.0)
    if not found:
        return []
    hz = np.array([p.hz for p in found])
    db = np.array([p.db for p in found])
    guess = _equal_tempered(midi)
    near = np.abs(1200.0 * np.log2(hz / guess)) <= PITCH_CENTS
    if not near.any():
        return []
    first = int(np.flatnonzero(near)[np.argmax(db[near])])
    series = [(1, float(hz[first]), float(db[first]))]
    spacing = float(hz[first])
    for number in range(2, MOST_PARTIALS + 1):
        # From the last one found: a partial missing between (at a node of the strike, say) is
        # stepped over.
        expected = series[-1][1] + spacing * (number - series[-1][0])
        if expected > HIGHEST_HZ or expected > audio.rate / 2.0:
            break
        close = np.abs(hz - expected) <= 0.15 * series[0][1]
        if not close.any():
            continue
        pick = int(np.flatnonzero(close)[np.argmax(db[close])])
        last_number, last_hz, _ = series[-1]
        spacing = (float(hz[pick]) - last_hz) / (number - last_number)
        series.append((number, float(hz[pick]), float(db[pick])))
    return series


def _noise(audio: Audio, hz: float, spacing: float, onset: float) -> float | None:
    """The level of the recording's noise at `hz`, in dB: the quieter of up to `NOISE_SPAN` before
    the note and the recording's last `NOISE_SPAN` (an upper bound, if the note still rings
    there); None when neither stretch is long enough to measure. In our renders, the stretch
    before a note holds the previous one dying under its damper, far above any noise, and the
    render's silent end is the quieter: so the noise never cuts our own fits short."""
    end = len(audio.samples) / audio.rate
    found: list[float] = []
    for start, stop in ((max(0.0, onset - NOISE_SPAN), onset - 0.02), (end - NOISE_SPAN, end)):
        if stop - start < 0.2 or (start < onset + DECAY_TO and stop > onset):
            continue
        curve = partial_level(audio, hz, start, stop, spacing=spacing)
        if len(curve.db):
            found.append(float(np.median(curve.db)))
    return min(found) if found else None


def _rate(audio: Audio, hz: float, spacing: float, onset: float) -> float | None:
    """A partial's decay over its first three seconds, in dB/s (negative as it falls): a line
    fitted to its level averaged as power over `DECAY_SMOOTHING`, until it comes within
    `DECAY_ABOVE_NOISE_DB` of the noise. A fit over one second (before step 9.2) lands wherever a
    unison's beats happen to fall: moving its start by 0.15 s could turn -22 dB/s into +1."""
    spacing = max(spacing * 0.5, 4.0)
    curve = partial_level(audio, hz, onset + DECAY_FROM, onset + DECAY_TO, spacing=spacing)
    hop = float(curve.times[1] - curve.times[0]) if len(curve.times) > 1 else 0.0
    count = round(DECAY_SMOOTHING / hop) if hop > 0.0 else 0
    if count < 1 or len(curve.times) < count + 10:
        return None
    power = np.convolve(10.0 ** (curve.db / 10.0), np.ones(count) / count, mode="valid")
    db = 10.0 * np.log10(np.maximum(power, 1e-30))
    times = curve.times[count // 2 : count // 2 + len(db)]
    noise = _noise(audio, hz, spacing, onset)
    if noise is not None:
        below = np.flatnonzero(db < noise + DECAY_ABOVE_NOISE_DB)
        if len(below):
            times, db = times[: below[0]], db[: below[0]]
    if len(times) < 2 or times[-1] - times[0] < DECAY_SHORTEST:
        return None
    slope, _ = np.polyfit(times, db, 1)
    return float(slope)


def _lean(audio: Audio, onset: float) -> float | None:
    """How much louder the left ear hears the note's first second than the right, in dB."""
    if audio.left is None or audio.right is None:
        return None
    first = round(onset * audio.rate)
    last = round((onset + 1.0) * audio.rate)
    left = float(np.mean(audio.left[first:last] ** 2))
    right = float(np.mean(audio.right[first:last] ** 2))
    if left <= 0.0 or right <= 0.0:
        return None
    return 10.0 * math.log10(left / right)


def _level(audio: Audio, onset: float) -> float | None:
    """How loud the note's first second is, in dB (rms, a full-scale sine at -3 dB)."""
    piece = audio.samples[round(onset * audio.rate) : round((onset + 1.0) * audio.rate)]
    power = float(np.mean(piece**2)) if len(piece) else 0.0
    return round(10.0 * math.log10(power), 2) if power > 0.0 else None


def measure(audio: Audio, midi: int, onset: float) -> Measures:
    """Note `midi`, struck at `onset` seconds into `audio`."""
    series = _find_partials(audio, midi, onset)
    if not series:
        return Measures(
            hz=_equal_tempered(midi), lean_db=_lean(audio, onset), level_db=_level(audio, onset)
        )
    _, hz, fundamental_db = series[0]
    loudest = max(db for _, _, db in series)
    balance = {n: round(db - fundamental_db, 2) for n, _, db in series if n > 1}
    decay: dict[int, float] = {}
    for n, at, db in series:
        if db >= loudest - DECAY_RANGE_DB:
            rate = _rate(audio, at, hz, onset)
            if rate is not None:
                decay[n] = round(rate, 2)
    early = _centroid(audio, onset + EARLY_FROM, onset + EARLY_TO, hz)
    late = _centroid(audio, onset + LATE_FROM, onset + LATE_TO, hz)
    return Measures(
        hz=round(hz, 3),
        balance=balance,
        brightness_early=None if early is None else round(early, 3),
        brightness_late=None if late is None else round(late, 3),
        decay=decay,
        lean_db=None if (lean := _lean(audio, onset)) is None else round(lean, 2),
        level_db=_level(audio, onset),
    )


def first_onset(audio: Audio) -> float:
    """Where a recording's one note starts: its first onset, or its first loud sample."""
    found = onsets(audio)
    if found:
        return found[0]
    loudest = float(np.abs(audio.samples).max())
    return float(np.argmax(np.abs(audio.samples) > 0.1 * loudest)) / audio.rate


# --- Comparing --------------------------------------------------------------------------------


@dataclass(frozen=True)
class Check:
    """One quantity of one note at one loudness: ours, each reference's, and whether ours lands
    within their spread widened by the margin."""

    midi: int
    loudness: str
    quantity: str
    ours: float | None
    references: dict[str, float]
    low: float | None
    high: float | None

    @property
    def within(self) -> bool | None:
        """None when it can't be told: a value missing."""
        if self.ours is None or self.low is None or self.high is None:
            return None
        return self.low <= self.ours <= self.high


def _spread(quantity: str, values: Iterable[float]) -> tuple[float, float]:
    found = list(values)
    low, high = min(found), max(found)
    if quantity.startswith("brightness"):
        return low / MARGIN_RATIO, high * MARGIN_RATIO
    if quantity.startswith("decay"):
        # Rates fall (negative): widen by a share of each end, and a decibel a second at least.
        return low - max(abs(low) * MARGIN_RATE, 1.0), high + max(abs(high) * MARGIN_RATE, 1.0)
    return low - MARGIN_DB, high + MARGIN_DB


def _quantities(m: Measures) -> dict[str, float]:
    values: dict[str, float] = {}
    for n, db in m.balance.items():
        if n <= 6:
            values[f"balance {n}"] = db
    if m.brightness_early is not None:
        values["brightness early"] = m.brightness_early
    if m.brightness_late is not None:
        values["brightness late"] = m.brightness_late
    for n, rate in m.decay.items():
        if n <= 8:
            values[f"decay {n}"] = rate
    return values


def checks(
    midi: int, loudness: str, ours: Measures, references: dict[str, Measures]
) -> list[Check]:
    """Each quantity the close references measure, ours against their spread; and, against the
    binaural head, how far the note leans."""
    result: list[Check] = []
    close = {s: _quantities(m) for s, m in references.items() if s in CLOSE}
    mine = _quantities(ours)
    names = sorted({q for values in close.values() for q in values}, key=_order)
    for quantity in names:
        theirs = {s: v[quantity] for s, v in close.items() if quantity in v}
        low, high = _spread(quantity, theirs.values())
        result.append(Check(midi, loudness, quantity, mine.get(quantity), theirs, low, high))
    head = references.get("binaural")
    if head is not None and head.lean_db is not None:
        result.append(
            Check(
                midi,
                loudness,
                "lean",
                ours.lean_db,
                {"binaural": head.lean_db},
                head.lean_db - MARGIN_DB,
                head.lean_db + MARGIN_DB,
            )
        )
    return result


#: The note every other one's level is measured against, at the same loudness: middle C.
LEVEL_AGAINST = 60


def level_checks(
    measured: dict[tuple[int, str], tuple[Measures, dict[str, Measures]]],
) -> list[Check]:
    """Each note's level against middle C's at the same loudness (`level`), ours against the
    close references' spread: each reference's microphones stayed put for every note, so how loud
    one note is against another is theirs to tell. `measured` holds, by (note, loudness), ours and
    the references' measures."""
    result: list[Check] = []
    for (midi, loudness), (ours, references) in measured.items():
        if midi == LEVEL_AGAINST or (LEVEL_AGAINST, loudness) not in measured:
            continue
        our_c4, their_c4 = measured[(LEVEL_AGAINST, loudness)]
        theirs: dict[str, float] = {}
        for source, m in references.items():
            c4 = their_c4.get(source)
            if (
                source in CLOSE
                and c4 is not None
                and c4.level_db is not None
                and m.level_db is not None
            ):
                theirs[source] = round(m.level_db - c4.level_db, 2)
        if not theirs:
            continue
        mine = (
            None
            if ours.level_db is None or our_c4.level_db is None
            else round(ours.level_db - our_c4.level_db, 2)
        )
        low, high = _spread("level", theirs.values())
        result.append(Check(midi, loudness, "level", mine, theirs, low, high))
    return result


def _order(quantity: str) -> tuple[int, int]:
    kinds = ("balance", "brightness", "decay")
    kind = next((i for i, k in enumerate(kinds) if quantity.startswith(k)), len(kinds))
    tail = quantity.rsplit(" ", 1)[-1]
    return kind, int(tail) if tail.isdigit() else (0 if tail == "early" else 1)


# --- Rendering ours ---------------------------------------------------------------------------


def _midi_file(notes: list[tuple[int, int]]) -> bytes:
    """A MIDI file (type 0) striking each (note, velocity) in turn, `SPACING` apart, held `HELD`."""
    ticks = 480  # a beat a second
    timed: list[tuple[int, bytes]] = []
    for index, (midi, velocity) in enumerate(notes):
        start = round(index * SPACING * ticks)
        timed.append((start, bytes([0x90, midi, velocity])))
        timed.append((start + round(HELD * ticks), bytes([0x80, midi, 0])))
    track = b"\x00\xff\x51\x03\x0f\x42\x40"
    now = 0
    for tick, message in sorted(timed, key=lambda t: (t[0], t[1][0] == 0x90)):
        delta = tick - now
        groups = [delta & 0x7F]
        delta >>= 7
        while delta:
            groups.append((delta & 0x7F) | 0x80)
            delta >>= 7
        track += bytes(reversed(groups)) + message
        now = tick
    track += b"\x00\xff\x2f\x00"
    header = b"MThd" + (6).to_bytes(4, "big") + bytes([0, 0, 0, 1]) + ticks.to_bytes(2, "big")
    return header + b"MTrk" + len(track).to_bytes(4, "big") + track


def render_ours(notes: list[tuple[int, int]], folder: Path, settings: str = "") -> Audio:
    """Renders each (note, velocity) in turn with piano-lab's built-in settings plus `settings`
    (never the user's own settings.toml). Needs `PIANO_LAB_NODE` and `PIANO_LAB_COMMAND`, which
    the npm task sets."""
    folder.mkdir(parents=True, exist_ok=True)
    piece = folder / "compared.mid"
    piece.write_bytes(_midi_file(notes))
    settings_file = folder / "settings.toml"
    settings_file.write_text(settings, encoding="utf-8")
    wav = folder / "compared.wav"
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
    if result.returncode != 0:
        raise RuntimeError(result.stderr.strip() or "piano-lab render failed")
    return read_wav(wav)


#: What each reference measures, by (note, loudness) and source.
Theirs = dict[tuple[int, str], dict[str, Measures]]


def measure_references(cache: Path, notes: tuple[int, ...] = COMPARED) -> Theirs:
    """Each reference in `cache` of `notes`, at every loudness, measured: the slow part of a
    comparison, the same every time."""
    theirs: Theirs = {}
    for midi in notes:
        for loudness in LOUDNESSES:
            references: dict[str, Measures] = {}
            for source in SOURCES:
                reference = find(midi, loudness, source)
                if reference is not None and (cache / reference.file).exists():
                    recording = load(cache, reference)
                    references[source] = measure(recording, midi, first_onset(recording))
            theirs[(midi, loudness)] = references
    return theirs


def measure_ours(
    folder: Path, notes: tuple[int, ...] = COMPARED, settings: str = ""
) -> dict[tuple[int, str], Measures]:
    """`notes` at every loudness, rendered with the built-in settings plus `settings` and
    measured."""
    played = [(midi, loudness) for midi in notes for loudness in LOUDNESSES]
    audio = render_ours([(m, VELOCITIES[loud]) for m, loud in played], folder, settings)
    return {key: measure(audio, key[0], index * SPACING) for index, key in enumerate(played)}


def judge(ours: dict[tuple[int, str], Measures], theirs: Theirs) -> list[Check]:
    """Every check of `ours` against `theirs`, note by note and loudness by loudness."""
    result: list[Check] = []
    measured: dict[tuple[int, str], tuple[Measures, dict[str, Measures]]] = {}
    for key, mine in ours.items():
        references = theirs.get(key, {})
        result.extend(checks(key[0], key[1], mine, references))
        measured[key] = (mine, references)
    return result + level_checks(measured)


def compare(cache: Path, folder: Path, notes: tuple[int, ...] = COMPARED) -> list[Check]:
    """Renders `notes` at every loudness, measures them and the references, and checks each."""
    return judge(measure_ours(folder, notes), measure_references(cache, notes))


def losses_of_ours(folder: Path, settings: str = "") -> list[dict[str, object]]:
    """`piano-lab losses` with piano-lab's built-in settings plus `settings`: where each key's
    first partials lose their energy, in dB/s (step 7.3). Needs the same environment as
    `render_ours`."""
    folder.mkdir(parents=True, exist_ok=True)
    settings_file = folder / "losses.toml"
    settings_file.write_text(settings, encoding="utf-8")
    command = [
        os.environ["PIANO_LAB_NODE"],
        os.environ["PIANO_LAB_COMMAND"],
        "losses",
        "--settings",
        str(settings_file),
    ]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(result.stderr.strip() or "piano-lab losses failed")
    table: list[dict[str, object]] = json.loads(result.stdout)
    return table


#: The breakdown's columns: one string's own losses, then the struck unison's.
LOSSES = ("air", "steel", "heat", "bridge", "struck")


def breakdown(table: list[dict[str, object]], found: list[Check], loudness: str = "mf") -> str:
    """The compared notes' losses beside what each partial was measured to lose over its first
    second, at `loudness`, ours and the references' (`decay n` with its sign turned, so every
    column is dB/s lost), as Markdown. Every key's losses are in `table`."""
    measured = {(c.midi, c.quantity): c for c in found if c.loudness == loudness}

    def show(value: float | None) -> str:
        return "" if value is None else f"{-value:.1f}"

    lines = [
        f"## Where each partial's energy goes ({loudness})",
        "",
        "dB/s lost. One string alone: to the air, the steel, its heat and the bridge; then its "
        "strings struck together, moving as one; then the first three seconds as measured.",
        "",
        "| Note | Partial | Hz | Air | Steel | Heat | Bridge | Struck | Ours | Steinway B | "
        "Steinway D |",
        "|---|---|---|---|---|---|---|---|---|---|---|",
    ]
    keys = {int(str(key["note"])): key for key in table}
    for midi in sorted({c.midi for c in found}):
        key = keys.get(midi)
        if key is None:
            continue
        partials = key["partials"]
        assert isinstance(partials, list)
        for partial in partials:
            number = partial["number"]
            check = measured.get((midi, f"decay {number}"))
            ours = None if check is None else check.ours
            refs = {} if check is None else check.references
            losses = " | ".join(
                "" if partial[name] is None else f"{partial[name]:.1f}" for name in LOSSES
            )
            hz = "" if partial["hz"] is None else f"{partial['hz']:.0f}"
            lines.append(
                f"| {note_name(midi)} | {number} | {hz} | {losses} | {show(ours)} | "
                f"{show(refs.get('iowa'))} | {show(refs.get('pianobar'))} |"
            )
    return "\n".join(lines)


def summary(found: list[Check]) -> str:
    """The checks as a Markdown report: a line for each, and the count outside."""
    lines = ["| Note | Loudness | Quantity | Ours | Steinway B | Steinway D | Binaural | Range | |"]
    lines.append("|---|---|---|---|---|---|---|---|---|")

    def show(value: float | None) -> str:
        return "" if value is None else f"{value:g}"

    for c in found:
        mark = {True: "", False: "outside", None: "?"}[c.within]
        lines.append(
            f"| {note_name(c.midi)} | {c.loudness} | {c.quantity} | {show(c.ours)} | "
            f"{show(c.references.get('iowa'))} | {show(c.references.get('pianobar'))} | "
            f"{show(c.references.get('binaural'))} | {show(c.low)} to {show(c.high)} | {mark} |"
        )
    outside = sum(1 for c in found if c.within is False)
    told = sum(1 for c in found if c.within is not None)
    lines.append("")
    lines.append(f"{outside} of {told} measurements fall outside the references' spread.")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    """`piano-lab-compare`: our piano measured beside the references."""
    parser = argparse.ArgumentParser(
        prog="npm run compare --",
        description="Renders notes on piano-lab and measures them beside real pianos' recordings.",
    )
    parser.add_argument("--cache", type=Path, help="where `npm run references` keeps them")
    parser.add_argument(
        "-o", "--out", type=Path, default=Path("comparison"), help="where to write the report"
    )
    args = parser.parse_args(argv)
    cache: Path = args.cache or default_cache(Path.cwd())
    out: Path = args.out
    if not cache.exists():
        print(f"error: no references in {cache}: run `npm run references` first", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory() as scratch:
        try:
            found = compare(cache, Path(scratch))
            table = losses_of_ours(Path(scratch))
        except (OSError, ValueError, RuntimeError) as error:
            print(f"error: {error}", file=sys.stderr)
            return 1
    out.mkdir(parents=True, exist_ok=True)
    (out / "comparison.json").write_text(
        json.dumps([asdict(c) | {"within": c.within} for c in found], indent=2), encoding="utf-8"
    )
    (out / "losses.json").write_text(json.dumps(table, indent=1), encoding="utf-8")
    report = summary(found)
    (out / "comparison.md").write_text(
        report + "\n\n" + breakdown(table, found) + "\n", encoding="utf-8"
    )
    print(report.rsplit("\n", 1)[-1])
    print(f"wrote {out / 'comparison.md'}, {out / 'comparison.json'} and {out / 'losses.json'}")
    return 0
