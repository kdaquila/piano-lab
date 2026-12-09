import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def green_lagrange_strain(
    deformation_gradients: Float[Array, "*points 3 3"],
) -> Float[Array, "*points 3 3"]:
    """The Green–Lagrange strain E at each point: stretch, blind to rotation (no unit).

    E = ½ (FᵀF - I). Turning a bit of steel without stretching it leaves FᵀF = I, so E = 0
    exactly however far it turns: that's what lets a vibrating wire swing without the
    model mistaking its swing for strain. For small stretches E is the familiar strain.
    Source: Bonet and Wood (2008), equation 3.15.
    """
    f = deformation_gradients
    return 0.5 * (jnp.einsum("...ki,...kj->...ij", f, f) - jnp.eye(3, dtype=f.dtype))
