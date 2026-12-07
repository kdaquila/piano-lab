"""Real pianos' recordings, the reference the piano is measured against (step 7.1): which ones,
where they come from, and fetching them into a local cache. They're measured, never played, and
never committed (see docs/plan/milestone-7.md).

- **University of Iowa MIS piano:** a Steinway B, each key at pp, mf and ff, two microphones
  8 inches above the strings. Free to use "without restrictions".
- **bitKlavier Grand (Princeton):** a Steinway D, 16 velocity layers every minor third from A0.
  Its Piano Bar pair sits inside the piano, close to the strings; its binaural head sits at the
  pianist's seat. CC BY 4.0. Denoised, with 5 ms fade-ins.
"""

import argparse
import sys
import urllib.error
import urllib.request
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

from .audio import Audio, read_audio

#: The notes fetched, every minor third from A0 to C8 (where bitKlavier has its samples).
NOTES = tuple(range(21, 109, 3))
#: The notes the comparison renders and reports on, and the sound tests check.
COMPARED = (33, 45, 57, 60, 69, 81, 93)
#: The loudnesses: each reference's layer for it, and the MIDI velocity ours plays it at.
LOUDNESSES = ("pp", "mf", "ff")
#: bitKlavier's layer for each loudness, of its 16.
LAYERS = {"pp": 4, "mf": 8, "ff": 14}
#: The MIDI velocity ours plays each loudness at: bitKlavier's layer's middle (each spans 8).
VELOCITIES = {"pp": 28, "mf": 60, "ff": 108}
#: The binaural head is fetched for the compared notes at these loudnesses.
BINAURAL_LOUDNESSES = ("mf", "ff")

_IOWA = "https://theremin.music.uiowa.edu/sound%20files/MIS/Piano_Other/piano/"
_BITKLAVIER = "https://g-ef94ef.f0ad1.36fe.data.globus.org/10.34770/"
_PIANO_BAR = _BITKLAVIER + "r75s-9j74/36/bitKlavierGrand_PianoBar_44k16b/"
_BINAURAL = _BITKLAVIER + "zztk-f783/35/bitKlavierGrand_Binaural_44k16b/"

#: Iowa didn't publish these (note, loudness).
_IOWA_MISSING = {(21, "pp"), (21, "mf")}

_SHARPS = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
_FLATS = ("C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B")

#: The sources: Iowa's Steinway B and bitKlavier's Steinway D, close up; and the D's binaural head.
SOURCES = ("iowa", "pianobar", "binaural")
#: The sources heard close up, which judge the tone.
CLOSE = ("iowa", "pianobar")


@dataclass(frozen=True)
class Reference:
    """One recording: of note `midi` at `loudness`, from `source`, kept in the cache at `file`
    (relative to it) and fetched from `url`."""

    source: str
    midi: int
    loudness: str
    file: str
    url: str


def note_name(midi: int, *, flats: bool = False) -> str:
    """`midi` as a note name with its octave (A4 is 69), spelled with sharps or flats."""
    names = _FLATS if flats else _SHARPS
    return f"{names[midi % 12]}{midi // 12 - 1}"


def catalogue() -> list[Reference]:
    """Every recording the references are made of."""
    found: list[Reference] = []
    for midi in NOTES:
        for loudness in LOUDNESSES:
            iowa = f"Piano.{loudness}.{note_name(midi, flats=True)}.aiff"
            if (midi, loudness) not in _IOWA_MISSING:
                found.append(Reference("iowa", midi, loudness, f"iowa/{iowa}", _IOWA + iowa))
            bar = f"{note_name(midi).replace('#', '%23')}v{LAYERS[loudness]}.wav"
            name = f"{note_name(midi)}v{LAYERS[loudness]}.wav"
            found.append(
                Reference(
                    "pianobar", midi, loudness, f"bitklavier-pianobar/{name}", _PIANO_BAR + bar
                )
            )
            if midi in COMPARED and loudness in BINAURAL_LOUDNESSES:
                found.append(
                    Reference(
                        "binaural", midi, loudness, f"bitklavier-binaural/{name}", _BINAURAL + bar
                    )
                )
    return found


def find(midi: int, loudness: str, source: str) -> Reference | None:
    """The recording of `midi` at `loudness` from `source`, if there is one."""
    return next(
        (
            r
            for r in catalogue()
            if r.midi == midi and r.loudness == loudness and r.source == source
        ),
        None,
    )


def default_cache(start: Path) -> Path:
    """Where the references are kept: `piano-lab-references` beside the repository that holds
    `start` (so every worktree beside it shares one cache)."""
    for folder in (start, *start.parents):
        if (folder / ".git").exists():
            return folder.parent / "piano-lab-references"
    return start / "piano-lab-references"


def load(cache: Path, reference: Reference) -> Audio:
    """The recording, read from the cache."""
    return read_audio(cache / reference.file)


def _download(url: str, to: Path) -> None:
    """Fetches `url` to `to`, kept only once it reads as sound."""
    request = urllib.request.Request(url, headers={"User-Agent": "piano-lab-references"})
    part = to.with_name(to.stem + ".part" + to.suffix)  # read by its suffix, like the file
    to.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(request, timeout=120) as response, part.open("wb") as out:
        while chunk := response.read(1 << 20):
            out.write(chunk)
    try:
        read_audio(part)
    except ValueError:
        part.unlink()
        raise
    part.replace(to)


def fetch(cache: Path, say: Callable[[str], None] = print) -> tuple[int, int]:
    """Fetches every recording missing from `cache`. How many were fetched, and how many were
    there already."""
    fetched = kept = 0
    for reference in catalogue():
        path = cache / reference.file
        if path.exists():
            kept += 1
            continue
        say(f"fetching {reference.file}")
        try:
            _download(reference.url, path)
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
            say(f"  not published: {reference.url}")
            continue
        fetched += 1
    return fetched, kept


def main(argv: list[str] | None = None) -> int:
    """`piano-lab-references`: fetches the references into the cache (see docs/rendering.md)."""
    parser = argparse.ArgumentParser(
        prog="npm run references --",
        description="Fetches real pianos' recordings into a local cache, for `npm run compare`.",
    )
    parser.add_argument(
        "--cache",
        type=Path,
        help="where to keep them (default: piano-lab-references beside the repository)",
    )
    args = parser.parse_args(argv)
    cache: Path = args.cache or default_cache(Path.cwd())
    try:
        fetched, kept = fetch(cache)
    except (OSError, ValueError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    print(f"{fetched} fetched, {kept} already there, in {cache}")
    return 0
