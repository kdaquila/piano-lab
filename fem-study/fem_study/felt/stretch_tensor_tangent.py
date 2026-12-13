import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def stretch_tensor_tangent(
    stretches: Float[Array, "*points 3 3"], squares_change: Float[Array, "*points 3 3"]
) -> Float[Array, "*points 3 3"]:
    """How the stretch tensor U = √C changes when C changes by dC (no unit).

    U·U = C, so U·dU + dU·U = dC: a Sylvester equation, solved here as a 9×9 linear system
    in the entries of dU. It's written with U alone, never U's eigenvectors, so it stays
    smooth when two principal stretches are equal (any unsqueezed felt) and can itself be
    differentiated, which the felt's stiffness needs. U is positive definite, so the
    system always has one answer.
    Source: Higham, "Functions of Matrices" (2008), chapter 6 (the square root's Fréchet
    derivative).
    """
    eye = jnp.eye(3, dtype=stretches.dtype)
    system = jnp.einsum("...ik,jl->...ijkl", stretches, eye) + jnp.einsum(
        "ik,...lj->...ijkl", eye, stretches
    )
    batch = stretches.shape[:-2]
    flat = system.reshape(*batch, 9, 9)
    answer = jnp.linalg.solve(flat, squares_change.reshape(*batch, 9, 1))
    return answer.reshape(*batch, 3, 3)
