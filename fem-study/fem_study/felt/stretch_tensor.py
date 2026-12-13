import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.stretch_tensor_tangent import stretch_tensor_tangent


@jax.custom_jvp
@jaxtyped(typechecker=beartype)
def stretch_tensor(squares: Float[Array, "*points 3 3"]) -> Float[Array, "*points 3 3"]:
    """The right stretch tensor U = √C, from the right Cauchy–Green tensor C = FᵀF (no unit).

    F = R·U splits a deformation into a rotation R and a pure stretch U. U's eigenvalues
    are the principal stretches μₖ, its eigenvectors the directions they act along: the
    three directions in which the felt is purely lengthened or shortened, with no shear.
    Computed from C's eigenvalues; its derivative comes from stretch_tensor_tangent.py,
    because JAX's own eigenvalue derivatives fail when two stretches are equal.
    Source: Bonet and Wood, "Nonlinear Continuum Mechanics for Finite Element Analysis"
    (2008), section 3.5.
    """
    squares_eig, directions = jnp.linalg.eigh(squares)
    principal = jnp.sqrt(squares_eig)
    return jnp.einsum("...ik,...k,...jk->...ij", directions, principal, directions)


stretch_tensor.defjvp(
    lambda primals, tangents: (
        stretch := stretch_tensor(primals[0]),
        stretch_tensor_tangent(stretch, tangents[0]),
    )
)
