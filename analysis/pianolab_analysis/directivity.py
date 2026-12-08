"""Where the piano's sound goes (step 8.3), drawn: `piano-lab directivity` with the lid off and on
its full stick, each octave band's index round the piano (level against the band's average, dB)
in two slices. Seen from above, round the board's plane (the mean of the rows just above and just
below it); and seen from the player, up and down through the treble side and the spine. Sized for
an agent to read (1600 by 700 pixels)."""

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import matplotlib as mpl

mpl.use("Agg")  # draws to files only; never opens a window
import matplotlib.pyplot as plt
import numpy as np

#: The lids drawn: off, and on its full stick (`soundboard.lid`).
LIDS = {"lid off": 0, "lid on the full stick": 2}

#: The lowest index drawn, dB; quieter directions sit on the middle.
FLOOR_DB = -15.0


def directivity_of_ours(folder: Path, settings: str = "") -> dict[str, object]:
    """`piano-lab directivity` with piano-lab's built-in settings plus `settings`. Needs
    `PIANO_LAB_NODE` and `PIANO_LAB_COMMAND`, as `compare.render_ours` does."""
    folder.mkdir(parents=True, exist_ok=True)
    settings_file = folder / "directivity.toml"
    settings_file.write_text(settings, encoding="utf-8")
    command = [
        os.environ["PIANO_LAB_NODE"],
        os.environ["PIANO_LAB_COMMAND"],
        "directivity",
        "--settings",
        str(settings_file),
    ]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(result.stderr.strip() or "piano-lab directivity failed")
    found: dict[str, object] = json.loads(result.stdout)
    return found


def _index(band: dict[str, object]) -> np.ndarray:
    """A band's index, [elevation, azimuth], with nothing reaching as the floor."""
    rows = band["index"]
    assert isinstance(rows, list)
    values = np.array([[FLOOR_DB if v is None else v for v in row] for row in rows], dtype=float)
    floored: np.ndarray = np.maximum(values, FLOOR_DB)
    return floored


def slices(
    found: dict[str, object], band: int
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """Band `band`'s two slices: round the board's plane (azimuths in radians, the index there),
    and up and down through the treble side and the spine (angles in radians, 0 toward the treble
    side and pi/2 straight up, the index there)."""
    azimuths = np.radians(np.array(found["azimuths"], dtype=float))
    elevations = np.array(found["elevations"], dtype=float)
    bands = found["bands"]
    assert isinstance(bands, list)
    index = _index(bands[band])
    # Round the board's plane: the rows nearest it, above and below, averaged as levels.
    nearest = np.argsort(np.abs(elevations))[:2]
    level = 10.0 * np.log10(np.mean(10.0 ** (index[nearest] / 10.0), axis=0))
    round_plane = (np.append(azimuths, azimuths[0]), np.append(level, level[0]))
    # Up and down: the treble side (azimuth 0) at its elevations, the spine (azimuth 180) at 180
    # less them.
    treble = int(np.argmin(np.abs(np.degrees(azimuths) - 0.0)))
    spine = int(np.argmin(np.abs(np.degrees(azimuths) - 180.0)))
    up = np.radians(elevations)
    angles = np.concatenate([up, math.pi - up[::-1]])
    through = np.concatenate([index[:, treble], index[::-1, spine]])
    order = np.argsort(np.mod(angles, 2 * math.pi))
    angles = np.mod(angles, 2 * math.pi)[order]
    through = through[order]
    return (
        round_plane[0],
        round_plane[1],
        np.append(angles, angles[0]),
        np.append(through, through[0]),
    )


def draw(found: dict[str, dict[str, object]], path: Path) -> None:
    """Draws each lid's directivity (`found`, by name) band by band into `path`, a PNG."""
    first = next(iter(found.values()))
    bands = first["bands"]
    assert isinstance(bands, list)
    figure, axes = plt.subplots(
        2, len(bands), subplot_kw={"projection": "polar"}, figsize=(16, 7), dpi=100, squeeze=False
    )
    for b, band in enumerate(bands):
        for name, data in found.items():
            round_az, round_level, up_angle, up_level = slices(data, b)
            axes[0][b].plot(round_az, round_level, label=name)
            axes[1][b].plot(up_angle, up_level, label=name)
        for row in (0, 1):
            axes[row][b].set_ylim(FLOOR_DB, 10.0)
            axes[row][b].set_yticks([-10.0, 0.0])
            axes[row][b].tick_params(labelsize=7)
            axes[row][b].set_xticklabels([])
        axes[0][b].set_title(f"{band['hz']} Hz", fontsize=10)
    axes[0][0].set_ylabel("from above\n(0 treble side,\n90 tail)", fontsize=9, labelpad=30)
    axes[1][0].set_ylabel("from the player\n(0 treble side,\n90 up)", fontsize=9, labelpad=30)
    axes[0][-1].legend(loc="upper left", bbox_to_anchor=(1.05, 1.0), fontsize=8)
    figure.suptitle("Where the sound goes: each band's level against its average, dB")
    figure.tight_layout()
    figure.savefig(path)
    plt.close(figure)


def main(argv: list[str] | None = None) -> int:
    """`piano-lab-directivity`: our piano's directivity, lid off and open, as JSON and a picture."""
    parser = argparse.ArgumentParser(
        prog="npm run directivity --",
        description="Works out where piano-lab's sound goes, lid off and open, and draws it.",
    )
    parser.add_argument(
        "-o", "--out", type=Path, default=Path("directivity"), help="where to write them"
    )
    args = parser.parse_args(argv)
    out: Path = args.out
    try:
        found: dict[str, dict[str, object]] = {}
        with tempfile.TemporaryDirectory() as scratch:
            for name, lid in LIDS.items():
                found[name] = directivity_of_ours(Path(scratch), f"[soundboard]\nlid = {lid}\n")
    except (OSError, ValueError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    out.mkdir(parents=True, exist_ok=True)
    (out / "directivity.json").write_text(json.dumps(found, indent=1), encoding="utf-8")
    draw(found, out / "directivity.png")
    print(f"wrote {out / 'directivity.json'} and {out / 'directivity.png'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
