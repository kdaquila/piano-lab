import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def displacement_gradients(
    displacements_m: Float[Array, "nodes 3"], geometry: ReferenceGeometry
) -> Float[Array, "elements points 3 3"]:
    """The displacement gradient H at every Gauss point: how the motion varies across the steel.

    H = ∂u/∂X = Σₙ uₙ ⊗ ∂Nₙ/∂X, from each node's displacement u from the slack wire. The
    deformation gradient is F = I + H; working with H instead keeps the small numbers small,
    so 32-bit arithmetic doesn't lose them next to the 1s of the identity.
    Source: Bonet and Wood (2008), equations 3.5 and 3.15.
    """
    element_displacements = displacements_m[geometry.elements]  # (elements, 27, 3)
    return jnp.einsum("eni,eqnj->eqij", element_displacements, geometry.shape_gradients)
