from pathlib import Path

import meshio
import numpy as np
from numpy.typing import ArrayLike

from fem_study.io.band_triangles import band_triangles
from fem_study.stringing.types.supports import Supports


def write_supports_vtu(path: Path, supports: Supports) -> None:
    """Save the supports' surfaces as triangles in a .vtu file, to show beside the wire.

    For looking only; contact uses the exact shapes (stringing/support_gaps.py). The pins
    are drawn 4 mm tall, the bridge top 8 mm wide, the agraffe's hole as a plain tube
    without its rounded edges. Each support's triangles carry its number (0 agraffe,
    1 bridge, 2 front pin, 3 back pin) in a "support" field to colour by.
    """
    s = supports
    around = np.linspace(0, 2 * np.pi, 33)[:-1]
    ones = np.ones(32)
    bands: list[tuple[np.ndarray, np.ndarray, float]] = []
    for label, px, py in (
        (2.0, s.front_pin_x_m, s.front_pin_y_m),
        (3.0, s.back_pin_x_m, s.back_pin_y_m),
    ):
        x, y = px + s.pin_radius_m * np.cos(around), py + s.pin_radius_m * np.sin(around)
        bands.append((np.c_[x, y, -2e-3 * ones], np.c_[x, y, 2e-3 * ones], label))

    y = s.agraffe_hole_radius_m * np.cos(around)
    z = s.agraffe_axis_z_m + s.agraffe_hole_radius_m * np.sin(around)
    start_ring = np.c_[s.agraffe_start_x_m * ones, y, z]
    bands.append((start_ring, np.c_[s.agraffe_end_x_m * ones, y, z], 0.0))

    r, z0 = s.bridge_edge_radius_m, s.bridge_line_z_m
    back = np.linspace(-np.pi / 2, np.pi / 2, 9)
    front = np.linspace(np.pi / 2, 3 * np.pi / 2, 9)
    x = np.r_[s.bridge_end_x_m + r * np.cos(back), s.bridge_start_x_m + r * np.cos(front)]
    z = np.r_[z0 + r * np.sin(back), z0 + r * np.sin(front)]
    wide = np.ones(len(x))
    bands.append((np.c_[x, -4e-3 * wide, z], np.c_[x, 4e-3 * wide, z], 1.0))

    points, triangles, labels, start = [], [], [], 0
    for ring_a, ring_b, label in bands:
        points.extend([ring_a, ring_b])
        triangles.append(band_triangles(start, len(ring_a)))
        labels.append(np.full(2 * len(ring_a), label))
        start += 2 * len(ring_a)

    cells: list[meshio.CellBlock | tuple[str, ArrayLike]] = [
        meshio.CellBlock("triangle", np.concatenate(triangles))
    ]
    cell_data: dict[str, list[ArrayLike]] = {"support": [np.concatenate(labels)]}
    path.parent.mkdir(parents=True, exist_ok=True)
    meshio.Mesh(np.concatenate(points), cells, cell_data=cell_data).write(path)
