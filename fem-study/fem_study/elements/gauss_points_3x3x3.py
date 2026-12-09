import itertools
import math

import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped


@jaxtyped(typechecker=beartype)
def gauss_points_3x3x3() -> tuple[Float[np.ndarray, "27 3"], Float[np.ndarray, " 27"]]:
    """The 27 Gauss–Legendre points of a brick and their weights, for integrating over it.

    In 1D, three points at ξ = -√(3/5), 0, √(3/5) with weights 5/9, 8/9, 5/9 integrate any
    polynomial up to degree 5 exactly over [-1, 1]; the brick takes every combination.
    Source: Abramowitz and Stegun, "Handbook of Mathematical Functions" (1964), table 25.4.
    """
    g = math.sqrt(3 / 5)
    line = [(-g, 5 / 9), (0.0, 8 / 9), (g, 5 / 9)]
    points, weights = [], []
    for (z, wz), (y, wy), (x, wx) in itertools.product(line, line, line):
        points.append((x, y, z))
        weights.append(wx * wy * wz)
    return np.array(points), np.array(weights)
