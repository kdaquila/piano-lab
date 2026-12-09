from dataclasses import dataclass

import numpy as np
from beartype import beartype
from jaxtyping import Float, Int, jaxtyped


@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class SectionMesh:
    """The wire's cross-section cut into 9-node quadrilaterals: one slice of the 3D mesh.

    Each cell lists its 9 points in lattice order, a + 3b, where a and b (0, 1, 2) step across
    the cell along its two sides; the sides are ordered so each cell runs counterclockwise
    seen from +x (looking from the bridge toward the agraffe), which keeps the 3D elements
    right-handed.
    """

    # Point positions (y, z), sideways and up, in metres.
    points_m: Float[np.ndarray, "points 2"]
    # For each cell, the indices of its 9 points.
    cells: Int[np.ndarray, "cells 9"]
