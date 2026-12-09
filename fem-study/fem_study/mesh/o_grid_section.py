import math

import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.mesh.types.section_mesh import SectionMesh


@jaxtyped(typechecker=beartype)
def o_grid_section(radius_m: float, inner_half_width_m: float) -> SectionMesh:
    """A round cross-section cut into 12 quadratic cells: an O-grid.

    A square in the middle, 2 × 2 cells, and a ring of 8 cells around it reaching out to the
    circle. A plain square grid can't fit a circle, and a pie of wedges squeezes its cells to
    nothing at the centre; the O-grid avoids both. 57 points: 25 in the square, then 16
    halfway out in the ring and 16 on the circle.

    The outer points sit exactly on the circle, 22.5° apart, so each ring cell's outer side
    is a quadratic curve through three points of the arc. Ring points halfway out lie midway
    between the square's edge and the circle. inner_half_width_m is half the square's side.
    """
    s = inner_half_width_m
    square = [(s * (0.5 * i - 1), s * (0.5 * j - 1)) for j in range(5) for i in range(5)]

    # The square's 16 edge points, counterclockwise from its corner at -45°, as grid
    # indices i + 5j, paired with the circle's 16 points at the same step around.
    edge: list[int] = []
    edge += [4 + 5 * j for j in range(4)]  # right side, going up
    edge += [i + 20 for i in range(4, 0, -1)]  # top, going left
    edge += [5 * j for j in range(4, 0, -1)]  # left side, going down
    edge += list(range(4))  # bottom, going right
    angles = [math.radians(-45 + 22.5 * m) for m in range(16)]
    circle = [(radius_m * math.cos(a), radius_m * math.sin(a)) for a in angles]
    halfway = [
        (0.5 * (square[edge[m]][0] + circle[m][0]), 0.5 * (square[edge[m]][1] + circle[m][1]))
        for m in range(16)
    ]
    points = square + halfway + circle

    cells: list[list[int]] = []
    for cj in range(2):  # the square's cells: a along +y, b along +z
        for ci in range(2):
            cells.append([(2 * ci + a) + 5 * (2 * cj + b) for b in range(3) for a in range(3)])
    for k in range(8):  # the ring's cells: a outward, b counterclockwise
        cell: list[int] = []
        for b in range(3):
            m = (2 * k + b) % 16
            cell += [edge[m], 25 + m, 41 + m]
        cells.append(cell)

    return SectionMesh(
        points_m=np.array(points, dtype=np.float64), cells=np.array(cells, dtype=np.int64)
    )
