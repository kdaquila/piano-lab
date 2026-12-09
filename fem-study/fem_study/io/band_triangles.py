import numpy as np
from beartype import beartype
from jaxtyping import Int, jaxtyped


@jaxtyped(typechecker=beartype)
def band_triangles(start: int, ring_points: int) -> Int[np.ndarray, "triangles 3"]:
    """The triangles of a closed band between two rings of points, as point numbers.

    The first ring is points start .. start+n-1, the second the next n, matching point by
    point; each pair of neighbours on both rings makes a quad, split into two triangles.
    """
    n = ring_points
    a = start + np.arange(n)
    b = start + (np.arange(n) + 1) % n
    first = np.stack([a, b, b + n], axis=1)
    second = np.stack([a, b + n, a + n], axis=1)
    return np.concatenate([first, second])
