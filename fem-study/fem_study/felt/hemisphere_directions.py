import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped


@jaxtyped(typechecker=beartype)
def hemisphere_directions(count: int) -> Float[np.ndarray, "count 3"]:
    """Unit vectors, count of them, spread evenly over the upper half sphere (z ≥ 0).

    A Fibonacci lattice: equal steps in z and the golden angle around the axis. Half a
    sphere covers every direction of a wave front, since n and -n are the same front.
    Source: González, "Measurement of areas on a sphere using Fibonacci and latitude–
    longitude lattices", Math. Geosci. 42 (2010).
    """
    k = np.arange(count) + 0.5
    z = 1 - k / count
    ring = np.sqrt(1 - z**2)
    angle = np.pi * (3 - np.sqrt(5)) * k
    return np.stack([ring * np.cos(angle), ring * np.sin(angle), z], axis=1)
