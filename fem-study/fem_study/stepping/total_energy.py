import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.strain_energy import strain_energy
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def total_energy(
    positions_m: Float[Array, "nodes 3"],
    velocities_m_per_s: Float[Array, "nodes 3"],
    model: SolidModel,
) -> Float[Array, ""]:
    """The wire's kinetic plus elastic energy, in joules.

    E = Σₙ ½ mₙ |vₙ|² + U. With no losses and the ends held still, nothing can add or remove
    energy, so it must stay constant: the strongest check that a time stepper is right.
    """
    kinetic = 0.5 * jnp.sum(model.masses_kg[:, None] * velocities_m_per_s**2)
    elastic = strain_energy(
        positions_m, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa
    )
    return kinetic + elastic
