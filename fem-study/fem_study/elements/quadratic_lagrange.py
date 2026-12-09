import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped


@jaxtyped(typechecker=beartype)
def quadratic_lagrange(xi: float) -> Float[np.ndarray, "2 3"]:
    """The three 1D quadratic shape functions at ξ, and their slopes.

    Row 0: N₀ = ξ(ξ - 1)/2, N₁ = 1 - ξ², N₂ = ξ(ξ + 1)/2, the parabolas that are 1 at their
    own node (ξ = -1, 0, 1) and 0 at the other two. Row 1: their derivatives dN/dξ =
    ξ - ½, -2ξ, ξ + ½. The 27-node brick's shape functions are products of three of these.
    Source: Zienkiewicz, Taylor and Zhu, "The Finite Element Method: Its Basis and
    Fundamentals", 7th ed. (2013), section 6.4.
    """
    return np.array(
        [
            [xi * (xi - 1) / 2, 1 - xi**2, xi * (xi + 1) / 2],
            [xi - 0.5, -2 * xi, xi + 0.5],
        ]
    )
