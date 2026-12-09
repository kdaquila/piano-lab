import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.quadratic_lagrange import quadratic_lagrange


@jaxtyped(typechecker=beartype)
def hex27_shape_values(xi: float, eta: float, zeta: float) -> Float[np.ndarray, " 27"]:
    """The brick's 27 shape functions at one point, in lattice order a + 3b + 9c (no unit).

    N_abc(ξ, η, ζ) = N_a(ξ)·N_b(η)·N_c(ζ), products of the 1D parabolas of
    quadratic_lagrange. They add up to 1 everywhere, so a field that's the same at every
    node is reproduced exactly.
    """
    u, v, w = quadratic_lagrange(xi)[0], quadratic_lagrange(eta)[0], quadratic_lagrange(zeta)[0]
    return np.einsum("c,b,a->cba", w, v, u).reshape(27)
