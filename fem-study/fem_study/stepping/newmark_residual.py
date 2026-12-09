import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.internal_forces import internal_forces
from fem_study.stepping.types.solid_model import SolidModel


@jax.jit
@jaxtyped(typechecker=beartype)
def newmark_residual(
    positions_m: Float[Array, "nodes 3"],
    predicted_m: Float[Array, "nodes 3"],
    previous_accel: Float[Array, "nodes 3"],
    model: SolidModel,
    time_step_s: Float[Array, ""],
) -> Float[Array, "nodes 3"]:
    """How far a guess for the next positions is from obeying Newton's law, in newtons.

    Newmark's average-acceleration method ties the next acceleration to the next positions,
        aₙ₊₁ = 4/Δt² · (xₙ₊₁ - xₙ - Δt·vₙ) - aₙ,
    with predicted_m = xₙ + Δt·vₙ. The residual M·aₙ₊₁ - f(xₙ₊₁) is zero at the right
    xₙ₊₁; Newton's method drives it there (newmark_step.py). Held nodes give zero.
    Source: Hughes (2000), section 9.1.
    """
    masses = model.masses_kg[:, None]
    next_accel = 4 / time_step_s**2 * (positions_m - predicted_m) - previous_accel
    forces = internal_forces(
        positions_m, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa
    )
    return model.free * (masses * next_accel - forces)
