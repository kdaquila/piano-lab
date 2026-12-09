import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def deformation_gradients(
    positions_m: Float[Array, "nodes 3"], geometry: ReferenceGeometry
) -> Float[Array, "elements points 3 3"]:
    """The deformation gradient F at every Gauss point: how the wire is stretched and turned.

    F = ∂x/∂X = Σₙ xₙ ⊗ ∂Nₙ/∂X, from the nodes' current positions x and the slack wire's
    shape-function gradients. F maps a tiny arrow in the slack wire onto the same bit of
    steel now: the identity where nothing has moved, a rotation where it's only turned.
    Source: Bonet and Wood (2008), equation 3.5 and section 9.2.
    """
    element_positions = positions_m[geometry.elements]  # (elements, 27, 3)
    return jnp.einsum("eni,eqnj->eqij", element_positions, geometry.shape_gradients)
