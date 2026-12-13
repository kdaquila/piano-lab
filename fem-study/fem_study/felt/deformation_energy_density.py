import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def deformation_energy_density(
    deformation_entries: Float[Array, "9"],
    axes: Float[Array, "3 3"],
    carried_pa: Float[Array, "3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, ""]:
    """The felt's step potential density at one point, from its deformation gradient, in J/m³.

    F's nine entries (row by row) give the strain E = ½(FᵀF - I), and the potential is
    step_energy_density.py's. Written in F so its second derivative is the tangent moduli
    (felt_moduli.py).
    """
    deformation = deformation_entries.reshape(3, 3)
    eye = jnp.eye(3, dtype=deformation.dtype)
    strains = 0.5 * (deformation.T @ deformation - eye)
    return step_energy_density(strains, axes, carried_pa, law, fraction)
