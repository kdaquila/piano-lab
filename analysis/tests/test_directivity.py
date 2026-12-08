"""The directivity drawing (step 8.3): its slices of `piano-lab directivity`'s JSON, its picture."""

import math
from pathlib import Path

import numpy as np

from pianolab_analysis.directivity import FLOOR_DB, draw, slices


def _found(lid: int) -> dict[str, object]:
    """A made-up directivity: 4 azimuths, 2 elevations, one band, loudest up and to the treble."""
    return {
        "lid": lid,
        "distance": 20,
        "azimuths": [0, 90, 180, 270],
        "elevations": [-20, 20],
        "bands": [
            {
                "hz": 1000,
                "watts": 1.0,
                # Below the board, then above it; null where nothing reaches.
                "index": [[-1.0, -2.0, -3.0, None], [5.0, 0.0, -6.0, 0.0]],
            }
        ],
    }


def test_round_the_plane_averages_the_rows_beside_it_as_levels() -> None:
    azimuth, level, _, _ = slices(_found(0), 0)
    assert len(azimuth) == 5 and azimuth[0] == azimuth[-1] == 0.0
    expected = 10.0 * math.log10((10 ** (-1.0 / 10) + 10 ** (5.0 / 10)) / 2)
    assert math.isclose(level[0], expected)
    # Nothing reaching counts as the floor.
    assert math.isclose(level[3], 10.0 * math.log10((10 ** (FLOOR_DB / 10) + 1.0) / 2))


def test_up_and_down_runs_through_the_treble_side_then_the_spine() -> None:
    _, _, angle, level = slices(_found(0), 0)
    found = dict(zip(np.round(np.degrees(angle)).astype(int).tolist(), level.tolist(), strict=True))
    assert found[20] == 5.0  # up toward the treble side
    assert found[340] == -1.0  # down toward the treble side
    assert found[160] == -6.0  # up toward the spine
    assert found[200] == -3.0  # down toward the spine
    assert angle[0] == angle[-1]


def test_it_draws_every_band_for_each_lid(tmp_path: Path) -> None:
    path = tmp_path / "directivity.png"
    draw({"off": _found(0), "open": _found(2)}, path)
    assert path.read_bytes().startswith(b"\x89PNG")
