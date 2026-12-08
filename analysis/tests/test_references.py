"""The sound-quality tests on real pianos (step 7.1): each compared note, at each loudness, lands
within the spread between the two Steinways (widened by a margin; see `compare`), and leans as the
binaural head hears it.

The known gaps, listed in reference_gaps.txt, are the work list for steps 7.2 to 7.6: each is
expected to fail, and reports how far it is. Once one passes, it fails until it's taken off the
list, so the list stays true.

Needs the references (`npm run references`) and piano-lab (the npm task says where); skipped
without them.
"""

from pathlib import Path

import pytest

from pianolab_analysis.compare import Check, compare
from pianolab_analysis.references import (
    BINAURAL_LOUDNESSES,
    COMPARED,
    LOUDNESSES,
    default_cache,
    note_name,
)

from .piano import available

CACHE = default_cache(Path(__file__).resolve().parent)
GAPS_FILE = Path(__file__).with_name("reference_gaps.txt")

QUANTITIES = (
    *(f"balance {n}" for n in range(2, 7)),
    "brightness early",
    "brightness late",
    *(f"decay {n}" for n in range(1, 9)),
)

CASES = (
    [
        (midi, loudness, quantity)
        for midi in COMPARED
        for loudness in LOUDNESSES
        for quantity in QUANTITIES
    ]
    + [(midi, loudness, "lean") for midi in COMPARED for loudness in BINAURAL_LOUDNESSES]
    + [(midi, loudness, "level") for midi in COMPARED if midi != 60 for loudness in LOUDNESSES]
)


def _key(midi: int, loudness: str, quantity: str) -> str:
    return f"{note_name(midi)} {loudness} {quantity}"


def _gaps() -> set[str]:
    lines = GAPS_FILE.read_text(encoding="utf-8").splitlines()
    return {line.strip() for line in lines if line.strip() and not line.startswith("#")}


@pytest.fixture(scope="module")
def measured(tmp_path_factory: pytest.TempPathFactory) -> dict[str, Check]:
    if not available():
        pytest.skip("piano-lab isn't built here: run through `npm run test:analysis`")
    if not CACHE.exists():
        pytest.skip(f"no references in {CACHE}: run `npm run references`")
    found = compare(CACHE, tmp_path_factory.mktemp("compared"))
    return {_key(c.midi, c.loudness, c.quantity): c for c in found}


@pytest.mark.parametrize(
    ("midi", "loudness", "quantity"), CASES, ids=[_key(*case) for case in CASES]
)
def test_ours_lands_within_the_references(
    midi: int, loudness: str, quantity: str, measured: dict[str, Check]
) -> None:
    key = _key(midi, loudness, quantity)
    check = measured.get(key)
    if check is None or check.within is None:
        pytest.skip(f"{key}: not measured on ours or the references")
    told = (
        f"{key}: ours {check.ours:g}, references {check.references}, "
        f"range {check.low:g} to {check.high:g}"
    )
    if key in _gaps():
        if check.within:
            pytest.fail(f"closed, take it off reference_gaps.txt: {told}")
        pytest.xfail(f"known gap: {told}")
    assert check.within, told
