import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def st_venant_kirchhoff_energy_density(
    strains: Float[Array, "*points 3 3"], lame_lambda_pa: float, shear_modulus_pa: float
) -> Float[Array, "*points"]:
    """The elastic energy stored per unit of slack volume at each point, in J/m³.

    W = ½ λ (tr E)² + μ tr(E²): Hooke's law, written with the Green–Lagrange strain so it
    stays exact however far the wire turns. It's the St Venant–Kirchhoff material, right
    while strains stay small (under 1% here) even when motions are large.
    Source: Bonet and Wood (2008), equation 6.21.
    """
    trace = jnp.trace(strains, axis1=-2, axis2=-1)
    squared = jnp.einsum("...ij,...ji->...", strains, strains)
    return 0.5 * lame_lambda_pa * trace**2 + shear_modulus_pa * squared
