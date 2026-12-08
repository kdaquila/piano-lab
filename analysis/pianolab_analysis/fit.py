"""Fitting the built-in piano to the references (step 7.5). `piano-lab-fit` searches the physical
settings that shape the tone, each within physical bounds around its built-in value, for the ones
that put our compared notes closest to the references' spread, measured as `piano-lab-compare`
measures them. See docs/rendering.md.

Each hammer curve is fitted as its built-in curve times a smooth ratio along the keyboard (the
exponent, plus a smooth difference): in logarithms, a level, a tilt and a bend, a parabola over the
keys, as a piano maker grades a set of hammers. Fitted key by key, the curves came out jagged,
fitting each note's quirks rather than a set of hammers. The board's loss factor and the rim's
depth are fitted as one value each. The unisons' detune isn't fitted: its built-in value is the
owner's choice (1.2 cents, step 7.5).

The search moves one setting at a time, up and down by a step, keeping what scores better, and
halves the steps once no setting moves: the measurements jump (a partial found or lost), which
leaves no slopes to follow.
"""

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict, dataclass
from pathlib import Path

from scipy.interpolate import PchipInterpolator

from .compare import (
    MARGIN_DB,
    MARGIN_RATE,
    MARGIN_RATIO,
    Check,
    Measures,
    Theirs,
    judge,
    measure_ours,
    measure_references,
)
from .references import COMPARED, default_cache

#: A check ours can't be measured on, where the references can: scored as this many margins out.
UNMEASURED = 2.0
#: The keys a curve's ends sit at: A0 and C8.
ENDS = (21, 108)
#: The curves fitted, and how far each may move at any key: the most a ratio's logarithm may
#: reach (the exponent: the most it may differ), physical bounds around built-in values that come
#: from published measurements (Claude's call during the unattended run, step 7.5).
CURVES = {
    "hammer.strikePosition": math.log(1.3),
    # A set of hammers weighs within about 30% of another maker's, key for key.
    "hammer.mass": math.log(1.4),
    "hammer.feltStiffness": math.log(4.0),
    "hammer.feltExponent": 0.5,
}
# The felt's loss isn't fitted: within a factor of 2 it moves none of the compared measurements by
# more than an eighth of a margin (`--sensitivity`), so they can't tell its value.
#: Each curve's first step, as a share of how far it may move.
FIRST_STEP = 0.25
#: The parts of a curve's smooth ratio.
PARTS = ("level", "tilt", "bend")


@dataclass(frozen=True)
class Knob:
    """One value the fit moves: setting `name`'s `part` of its smooth ratio, for a curve (None for
    a single value), within `low` to `high`, starting with steps of `step`."""

    name: str
    part: str | None
    low: float
    high: float
    step: float

    @property
    def label(self) -> str:
        return self.name if self.part is None else f"{self.name}.{self.part}"


def knobs() -> list[Knob]:
    """What the fit moves, and how far (see `CURVES`)."""
    found = [
        Knob(name, part, -reach, reach, reach * FIRST_STEP)
        for name, reach in CURVES.items()
        for part in PARTS
    ]
    found += [
        Knob("soundboard.lossFactor", None, 0.01, 0.04, 0.005),
        Knob("soundboard.rimDepth", None, 100.0, 350.0, 40.0),
    ]
    return found


def along(key: float) -> float:
    """Where `key` sits along the compared notes: -1 at the lowest, 1 at the highest, and held
    there beyond them, where no reference judges the fit."""
    low, high = min(COMPARED), max(COMPARED)
    return min(max((2.0 * key - low - high) / (high - low), -1.0), 1.0)


def shift(values: dict[str, float], name: str, key: float) -> float:
    """Curve `name`'s smooth ratio's logarithm at `key` (the exponent's difference), within how
    far it may move."""
    x = along(key)
    level, tilt, bend = (values.get(f"{name}.{part}", 0.0) for part in PARTS)
    reach = CURVES[name]
    return min(max(level + tilt * x + bend * x * x, -reach), reach)


def built_in() -> dict[str, object]:
    """Every setting's built-in value, from `piano-lab-audio schema` (`PIANO_LAB_AUDIO`)."""
    result = subprocess.run(
        [os.environ["PIANO_LAB_AUDIO"], "schema"], capture_output=True, text=True, check=False
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr.strip() or "piano-lab-audio schema failed")
    schema = json.loads(result.stdout)
    return {info["name"]: info["defaultValue"] for info in schema["settings"]}


def curve_at(points: list[list[float]], key: float) -> float:
    """A curve's value at `key`, as piano-lab has it: PCHIP through the logarithms, flat beyond
    its ends."""
    if len(points) == 1:
        return float(points[0][1])
    keys = [float(p[0]) for p in points]
    logs = [math.log(float(p[1])) for p in points]
    clamped = min(max(key, keys[0]), keys[-1])
    return float(math.exp(float(PchipInterpolator(keys, logs)(clamped))))


def settings_for(values: dict[str, float], defaults: dict[str, object]) -> dict[str, object]:
    """The settings `values` (by knob label) make: each fitted curve its built-in one times its
    smooth ratio (the exponent, plus its difference), at its own points, the compared keys and its
    ends; each single value as it is."""
    result: dict[str, object] = {}
    for knob in knobs():
        if knob.part is None and knob.label in values:
            result[knob.name] = round(values[knob.label], 4)
    for name in CURVES:
        if not any(f"{name}.{part}" in values for part in PARTS):
            continue
        points = defaults[name]
        assert isinstance(points, list)
        keys = sorted({*(int(p[0]) for p in points), *COMPARED, *ENDS})
        fitted = []
        for key in keys:
            base = curve_at(points, key)
            moved = shift(values, name, key)
            value = base + moved if name == "hammer.feltExponent" else base * math.exp(moved)
            fitted.append([key, float(f"{value:.4g}")])
        result[name] = fitted
    return result


def toml(settings: dict[str, object]) -> str:
    """`settings` as settings.toml sections."""
    sections: dict[str, list[str]] = {}
    for name, value in settings.items():
        section, key = name.split(".", 1)
        sections.setdefault(section, []).append(f"{key} = {json.dumps(value)}")
    return "".join(f"[{s}]\n" + "\n".join(lines) + "\n" for s, lines in sections.items())


def _excess(check: Check) -> float:
    """How far outside the references' spread `check` lands, in margins (0 within it)."""
    if check.within is None:
        return UNMEASURED if check.ours is None and check.low is not None else 0.0
    if check.within:
        return 0.0
    assert check.ours is not None and check.low is not None and check.high is not None
    if check.quantity.startswith("brightness"):
        if check.ours <= 0.0:
            return UNMEASURED
        edge = check.low if check.ours < check.low else check.high
        return abs(math.log(check.ours / edge)) / math.log(MARGIN_RATIO)
    if check.quantity.startswith("decay"):
        edge = check.low if check.ours < check.low else check.high
        return abs(check.ours - edge) / max(abs(edge) * MARGIN_RATE, 1.0)
    edge = check.low if check.ours < check.low else check.high
    return abs(check.ours - edge) / MARGIN_DB


def score(found: list[Check]) -> float:
    """How far ours lands from the references: each check's distance outside their spread, in
    margins, summed (0 when every one lands within)."""
    return round(sum(_excess(c) for c in found), 3)


@dataclass
class Trial:
    values: dict[str, float]
    score: float
    outside: int


def search(
    trial: Callable[[dict[str, float]], Trial],
    start: dict[str, float],
    budget: int,
    log: Callable[[str], None],
    parallel: int = 2,
) -> Trial:
    """Coordinate search from `start` over `knobs()`, within `budget` trials."""
    moves = knobs()
    steps = {k.label: k.step for k in moves}
    best = trial(start)
    used = 1
    log(f"start: {best.score} ({best.outside} outside)")
    with ThreadPoolExecutor(parallel) as pool:
        for _ in range(6):
            if used >= budget:
                break
            moved = True
            while moved and used < budget:
                moved = False
                for knob in moves:
                    if used >= budget:
                        break
                    here = best.values[knob.label]
                    step = steps[knob.label]
                    tries = [here + step, here - step]
                    tries = [min(max(t, knob.low), knob.high) for t in tries]
                    tries = [t for t in tries if not math.isclose(t, here)]
                    candidates = [best.values | {knob.label: t} for t in tries]
                    found = list(pool.map(trial, candidates))
                    used += len(found)
                    better = min(found, key=lambda t: t.score, default=None)
                    if better is not None and better.score < best.score:
                        best = better
                        moved = True
                        log(
                            f"{used}: {knob.label} -> {better.values[knob.label]:.4g}: "
                            f"{best.score} ({best.outside} outside)"
                        )
            for knob in moves:
                steps[knob.label] /= 2
            log(f"{used}: smaller steps")
    return best


#: The kinds of measurement, for the sensitivity map's columns.
KINDS = ("balance", "brightness", "decay", "level", "lean")
#: Two knobs whose effects point this nearly the same way (or opposite) may stand in for each
#: other: the fit can't tell them apart from these measurements.
CONFOUNDED = 0.8


def _unit(check: Check) -> float:
    """What a margin of `check`'s quantity is, as `_excess` counts it (brightness: in logs). A
    decay's is a share of ours at the start, where `_excess` takes the references' nearer edge: the
    same within the spread's few dB/s, and the map only ranks effects."""
    if check.quantity.startswith("brightness"):
        return math.log(MARGIN_RATIO)
    if check.quantity.startswith("decay"):
        base = check.ours if check.ours is not None else 0.0
        return max(abs(base) * MARGIN_RATE, 1.0)
    return MARGIN_DB


def _value(check: Check) -> float | None:
    if check.ours is None:
        return None
    if check.quantity.startswith("brightness"):
        return math.log(check.ours) if check.ours > 0.0 else None
    return check.ours


def effects(
    up: list[Check], down: list[Check], base: list[Check], scale: float = 1.0
) -> dict[str, float]:
    """How far each measurement moves, in margins, from a knob's step `down` to its step `up`,
    times `scale`, by (note, loudness, quantity); those either side can't measure are left out."""
    units = {(c.midi, c.loudness, c.quantity): _unit(c) for c in base}
    lows = {(c.midi, c.loudness, c.quantity): _value(c) for c in down}
    moved: dict[str, float] = {}
    for check in up:
        key = (check.midi, check.loudness, check.quantity)
        high, low = _value(check), lows.get(key)
        if high is not None and low is not None and key in units:
            moved[f"{key[0]} {key[1]} {key[2]}"] = scale * (high - low) / units[key]
    return moved


def similarity(a: dict[str, float], b: dict[str, float]) -> float:
    """How nearly two knobs' effects point the same way: their cosine, over what both measure."""
    shared = a.keys() & b.keys()
    dot = sum(a[k] * b[k] for k in shared)
    size = math.sqrt(sum(a[k] ** 2 for k in shared) * sum(b[k] ** 2 for k in shared))
    return dot / size if size > 0.0 else 0.0


def sensitivity_report(moved: dict[str, dict[str, float]]) -> str:
    """The sensitivity map: each knob's effect on each kind of measurement (the root mean square
    of how far its measurements move, in margins, over a step either side), and the pairs of knobs
    whose effects point nearly the same way."""
    lines = [
        "# What each setting moves",
        "",
        "Each knob stepped down and up from the built-in piano; how far the measurements move, in "
        "margins (root mean square over each kind).",
        "",
        "| Knob | " + " | ".join(KINDS) + " |",
        "|---|" + "---|" * len(KINDS),
    ]
    for label, effect in moved.items():
        cells = []
        for kind in KINDS:
            found = [v for k, v in effect.items() if k.split(" ", 2)[2].startswith(kind)]
            cells.append(
                f"{math.sqrt(sum(v * v for v in found) / len(found)):.2f}" if found else ""
            )
        lines.append(f"| {label} | " + " | ".join(cells) + " |")
    pairs = []
    labels = list(moved)
    for i, a in enumerate(labels):
        for b in labels[i + 1 :]:
            cosine = similarity(moved[a], moved[b])
            if abs(cosine) >= CONFOUNDED:
                pairs.append((abs(cosine), a, b, cosine))
    lines += ["", "## Knobs that may stand in for each other", ""]
    if not pairs:
        lines.append(f"None: no two knobs' effects have a cosine beyond {CONFOUNDED}.")
    for _, a, b, cosine in sorted(pairs, reverse=True):
        lines.append(f"- {a} and {b}: {cosine:+.2f}")
    return "\n".join(lines) + "\n"


def sensitivity(
    judged: Callable[[dict[str, float]], list[Check]],
    start: dict[str, float],
    out: Path,
    log: Callable[[str], None],
) -> None:
    """Maps what each knob moves, a step either side of `start`, into `out`'s sensitivity.md and
    sensitivity.json."""
    base = judged(start)
    moved: dict[str, dict[str, float]] = {}
    with ThreadPoolExecutor(2) as pool:
        for knob in knobs():
            here = start[knob.label]
            high = min(here + knob.step, knob.high)
            low = max(here - knob.step, knob.low)
            up, down = pool.map(judged, [start | {knob.label: high}, start | {knob.label: low}])
            # A step cut short by a bound is scaled to the full two steps, so knobs compare alike.
            moved[knob.label] = effects(up, down, base, 2.0 * knob.step / (high - low))
            log(f"{knob.label}: {len(moved[knob.label])} measurements")
    (out / "sensitivity.md").write_text(sensitivity_report(moved), encoding="utf-8")
    (out / "sensitivity.json").write_text(json.dumps(moved, indent=1), encoding="utf-8")
    log(f"wrote {out / 'sensitivity.md'}")


def _load_theirs(path: Path) -> Theirs | None:
    if not path.exists():
        return None
    raw = json.loads(path.read_text(encoding="utf-8"))
    theirs: Theirs = {}
    for entry in raw:
        sources = {
            source: Measures(
                **(
                    m
                    | {
                        "balance": {int(n): v for n, v in m["balance"].items()},
                        "decay": {int(n): v for n, v in m["decay"].items()},
                    }
                )
            )
            for source, m in entry["sources"].items()
        }
        theirs[(entry["midi"], entry["loudness"])] = sources
    return theirs


#: How many values a pair grid tries of each knob, two steps either side of the start.
GRID_POINTS = 5


def grid_values(knob: Knob, here: float) -> list[float]:
    """`GRID_POINTS` values of `knob`, evenly spaced from two steps below `here` to two above,
    within its bounds."""
    low = max(here - 2.0 * knob.step, knob.low)
    high = min(here + 2.0 * knob.step, knob.high)
    return [low + (high - low) * i / (GRID_POINTS - 1) for i in range(GRID_POINTS)]


def grid_report(
    a: str, a_values: list[float], b: str, b_values: list[float], scores: list[list[float]]
) -> str:
    """A pair grid's scores, `a` down and `b` across, with the best `b` for each `a`. Where the
    measurements tell the two apart, the scores rise every way from one low; where one stands in
    for the other, they lie low along a valley: the best `b` moves with `a`, and the score barely
    changes along it."""
    lines = [
        f"# {a} against {b}",
        "",
        "The score at each pair of values, the rest held at the built-in piano (lower is closer "
        "to the references).",
        "",
        f"| {a} \\ {b} | " + " | ".join(f"{v:.4g}" for v in b_values) + " | best |",
        "|---|" + "---|" * (len(b_values) + 1),
    ]
    best_scores = []
    for value, row in zip(a_values, scores, strict=True):
        lowest = min(range(len(row)), key=lambda i: row[i])
        best_scores.append(row[lowest])
        cells = " | ".join(f"{s:.1f}" for s in row)
        lines.append(f"| {value:.4g} | {cells} | {b_values[lowest]:.4g} |")
    every = [s for row in scores for s in row]
    along_valley = max(best_scores) - min(best_scores)
    lines += [
        "",
        f"Along the valley (each row's best) the score spans {along_valley:.1f}; "
        f"over the whole grid, {max(every) - min(every):.1f}.",
    ]
    return "\n".join(lines) + "\n"


def check_pair(labels: tuple[str, str]) -> None:
    """Raises ValueError unless `labels` name two different knobs."""
    known = {k.label for k in knobs()}
    for label in labels:
        if label not in known:
            raise ValueError(f"no such knob: {label} (one of {', '.join(sorted(known))})")
    if labels[0] == labels[1]:
        raise ValueError(f"a grid needs two different knobs, not {labels[0]} twice")


def pair_grid(
    trial: Callable[[dict[str, float]], Trial],
    start: dict[str, float],
    labels: tuple[str, str],
    out: Path,
    log: Callable[[str], None],
) -> None:
    """Scores a grid of two knobs' values around `start` into `out`'s grid.md: a profile of two
    settings the sensitivity map flags as standing in for each other."""
    check_pair(labels)
    by_label = {k.label: k for k in knobs()}
    a, b = (by_label[label] for label in labels)
    a_values, b_values = grid_values(a, start[a.label]), grid_values(b, start[b.label])
    pairs = [start | {a.label: x, b.label: y} for x in a_values for y in b_values]
    with ThreadPoolExecutor(2) as pool:
        found = [t.score for t in pool.map(trial, pairs)]
    scores = [found[i * len(b_values) : (i + 1) * len(b_values)] for i in range(len(a_values))]
    (out / "grid.md").write_text(
        grid_report(a.label, a_values, b.label, b_values, scores), encoding="utf-8"
    )
    log(f"wrote {out / 'grid.md'}")


def _start(defaults: dict[str, object]) -> dict[str, float]:
    """Every knob at the built-in piano: each curve's ratio flat, each single value its own."""
    start = {k.label: 0.0 for k in knobs() if k.part is not None}
    for knob in knobs():
        if knob.part is None:
            value = defaults[knob.name]
            assert isinstance(value, (int, float))
            start[knob.label] = float(value)
    return start


def _save_theirs(path: Path, theirs: Theirs) -> None:
    raw = [
        {"midi": midi, "loudness": loud, "sources": {s: asdict(m) for s, m in sources.items()}}
        for (midi, loud), sources in theirs.items()
    ]
    path.write_text(json.dumps(raw), encoding="utf-8")


def _parser() -> argparse.ArgumentParser:
    """`piano-lab-fit`'s arguments."""
    parser = argparse.ArgumentParser(
        prog="npm run fit --",
        description="Fits piano-lab's tone settings, within physical bounds, to real pianos.",
    )
    parser.add_argument("--cache", type=Path, help="where `npm run references` keeps them")
    parser.add_argument("-o", "--out", type=Path, default=Path("fit"), help="where to write")
    parser.add_argument("--budget", type=int, default=600, help="the most renders to try")
    parser.add_argument(
        "--sensitivity",
        action="store_true",
        help="map what each setting moves, from the built-in piano, instead of fitting",
    )
    parser.add_argument(
        "--grid",
        nargs=2,
        metavar=("KNOB", "KNOB"),
        help="score a grid of two knobs (e.g. hammer.feltStiffness.level "
        "hammer.feltExponent.level) around the built-in piano, instead of fitting",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    """`piano-lab-fit`: the built-in piano's tone settings fitted to the references."""
    args = _parser().parse_args(argv)
    if args.grid:
        try:
            check_pair((args.grid[0], args.grid[1]))
        except ValueError as error:
            print(f"error: {error}", file=sys.stderr)
            return 1
    cache: Path = args.cache or default_cache(Path.cwd())
    out: Path = args.out
    if not cache.exists():
        print(f"error: no references in {cache}: run `npm run references` first", file=sys.stderr)
        return 1
    out.mkdir(parents=True, exist_ok=True)
    trials = (out / "trials.jsonl").open("a", encoding="utf-8")

    def log(line: str) -> None:
        print(line, flush=True)

    try:
        defaults = built_in()
        theirs_file = out / "references.json"
        theirs = _load_theirs(theirs_file)
        if theirs is None:
            log("measuring the references (once)")
            theirs = measure_references(cache)
            _save_theirs(theirs_file, theirs)
        with tempfile.TemporaryDirectory() as scratch:
            count = iter(range(1_000_000))

            def judged(values: dict[str, float]) -> list[Check]:
                settings = toml(settings_for(values, defaults))
                folder = Path(scratch) / str(next(count))
                return judge(measure_ours(folder, settings=settings), theirs)

            def trial(values: dict[str, float]) -> Trial:
                found = judged(values)
                result = Trial(values, score(found), sum(c.within is False for c in found))
                trials.write(json.dumps(asdict(result)) + "\n")
                trials.flush()
                return result

            start = _start(defaults)
            if args.sensitivity:
                sensitivity(judged, start, out, log)
                return 0
            if args.grid:
                pair_grid(trial, start, (args.grid[0], args.grid[1]), out, log)
                return 0
            best = search(trial, start, args.budget, log)
    except (OSError, ValueError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    finally:
        trials.close()
    fitted = settings_for(best.values, defaults)
    (out / "fitted.toml").write_text(toml(fitted), encoding="utf-8")
    (out / "fitted.json").write_text(
        json.dumps({"score": best.score, "outside": best.outside, "values": best.values}, indent=1),
        encoding="utf-8",
    )
    log(f"best: {best.score} ({best.outside} outside); wrote {out / 'fitted.toml'}")
    return 0
