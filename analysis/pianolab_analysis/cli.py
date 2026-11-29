"""`piano-lab-analyze <file.wav>`: measures a render, prints the measurements as JSON and draws its
spectrogram next to it. Run through `npm run analyze`; see docs/rendering.md."""

import argparse
import json
import sys
from pathlib import Path

from .audio import read_wav
from .report import analyse, to_json
from .spectrogram import draw


def spectrogram_path(wav: Path) -> Path:
    """Where the picture of `wav` goes by default: `song.wav` → `song.spectrogram.png`."""
    return wav.with_suffix(".spectrogram.png")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="npm run analyze --",
        description="Measures a WAV file note by note: onsets, pitches, partials, level and decay.",
    )
    parser.add_argument("wav", type=Path, help="the WAV file, e.g. from `npm run render`")
    picture = parser.add_mutually_exclusive_group()
    picture.add_argument(
        "--spectrogram",
        type=Path,
        metavar="PNG",
        help="where to draw the spectrogram (default: next to the WAV, as NAME.spectrogram.png)",
    )
    picture.add_argument(
        "--no-spectrogram", action="store_true", help="only print the measurements"
    )
    args = parser.parse_args(argv)

    wav: Path = args.wav
    try:
        audio = read_wav(wav)
    except (OSError, ValueError) as error:
        print(f"error: can't read {wav}: {error}", file=sys.stderr)
        return 1
    report = analyse(audio)
    result = {"file": str(wav), **to_json(report)}
    if not args.no_spectrogram:
        picture_path: Path = args.spectrogram or spectrogram_path(wav)
        try:
            draw(audio, report, picture_path)
        except OSError as error:
            print(f"error: can't write {picture_path}: {error}", file=sys.stderr)
            return 1
        result["spectrogram"] = str(picture_path)
    print(json.dumps(result, indent=2))
    return 0
