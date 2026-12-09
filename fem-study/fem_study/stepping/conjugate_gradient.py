from collections.abc import Callable

import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def conjugate_gradient(
    product: Callable[[Array], Array],
    right_side: Float[Array, "nodes 3"],
    inverse_diagonal: Float[Array, "nodes _"],
    tolerance: float,
    max_iterations: int,
) -> tuple[Float[Array, "nodes 3"], int]:
    """Solve A·u = b for u, given only how to multiply by A; also returns the iterations used.

    Preconditioned conjugate gradients, for A symmetric and positive definite (here
    4M/Δt² + K). Each iteration costs one product with A; it stops when the residual
    has shrunk by `tolerance` relative to b. inverse_diagonal is a cheap approximation
    of A⁻¹ (one number per entry) that cuts the iterations needed.
    Source: Saad, "Iterative Methods for Sparse Linear Systems", 2nd ed. (2003),
    algorithm 9.1.
    """
    u = jnp.zeros_like(right_side)
    r = right_side
    z = inverse_diagonal * r
    p = z
    rz = jnp.sum(r * z)
    target = tolerance * float(jnp.sqrt(jnp.sum(right_side**2)))
    for iteration in range(1, max_iterations + 1):
        ap = product(p)
        alpha = rz / jnp.sum(p * ap)
        u = u + alpha * p
        r = r - alpha * ap
        if float(jnp.sqrt(jnp.sum(r**2))) <= target:
            return u, iteration
        z = inverse_diagonal * r
        rz_new = jnp.sum(r * z)
        p = z + (rz_new / rz) * p
        rz = rz_new
    return u, max_iterations
