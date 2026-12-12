import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def axis_shears(
    strains: Float[Array, "*points 3 3"], axes: Float[Array, "*points 3 3"]
) -> Float[Array, "*points 3"]:
    """The felt's three shear strains between its axes, E'₀₁, E'₀₂ and E'₁₂ (no unit).

    The off-diagonal parts of the Green–Lagrange strain turned into the felt's axes,
    E' = Aᵀ·E·A. An engineering shear angle is twice each one.
    """
    turned = jnp.einsum("...ia,...ij,...jb->...ab", axes, strains, axes)
    return jnp.stack([turned[..., 0, 1], turned[..., 0, 2], turned[..., 1, 2]], axis=-1)
