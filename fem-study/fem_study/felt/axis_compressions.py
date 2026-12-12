import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def axis_compressions(
    strains: Float[Array, "*points 3 3"], axes: Float[Array, "*points 3 3"]
) -> Float[Array, "*points 3"]:
    """How much the felt is squeezed along each of its three axes (no unit; negative = stretched).

    The Green–Lagrange strain E is turned into the felt's own axes (the columns of `axes`,
    for hammer felt one of them points through the felt's thickness): E' = Aᵀ·E·A. Along
    axis a the stretch is λ = √(1 + 2E'ₐₐ), and the compression is c = 1 - λ, the
    engineering strain Stulov's law is written in (0.1 means 10% thinner).
    Source: Bonet and Wood (2008), section 3.5, for λ from E.
    """
    turned = jnp.einsum("...ia,...ij,...jb->...ab", axes, strains, axes)
    stretches_squared = 1 + 2 * jnp.diagonal(turned, axis1=-2, axis2=-1)
    return 1 - jnp.sqrt(stretches_squared)
