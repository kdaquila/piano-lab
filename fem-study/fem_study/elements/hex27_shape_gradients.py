import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.quadratic_lagrange import quadratic_lagrange


@jaxtyped(typechecker=beartype)
def hex27_shape_gradients(xi: float, eta: float, zeta: float) -> Float[np.ndarray, "27 3"]:
    """How each of the brick's 27 shape functions changes with ξ, η and ζ, at one point.

    N_abc(ξ, η, ζ) = N_a(ξ)·N_b(η)·N_c(ζ), the 1D parabolas of quadratic_lagrange, for node
    (a, b, c) in lattice order a + 3b + 9c. Row a + 3b + 9c holds
    (N_a'·N_b·N_c, N_a·N_b'·N_c, N_a·N_b·N_c'). Multiplying the element's node positions
    by these gives the Jacobian: how the element's own coordinates map onto real space.
    """
    u, v, w = quadratic_lagrange(xi), quadratic_lagrange(eta), quadratic_lagrange(zeta)
    gradients = np.empty((27, 3))
    for c in range(3):
        for b in range(3):
            for a in range(3):
                row = a + 3 * b + 9 * c
                gradients[row, 0] = u[1, a] * v[0, b] * w[0, c]
                gradients[row, 1] = u[0, a] * v[1, b] * w[0, c]
                gradients[row, 2] = u[0, a] * v[0, b] * w[1, c]
    return gradients
