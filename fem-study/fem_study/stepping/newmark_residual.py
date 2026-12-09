import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.solid_forces import solid_forces
from fem_study.stepping.types.solid_model import SolidModel


@jax.jit
@jaxtyped(typechecker=beartype)
def newmark_residual(
    displacements_m: Float[Array, "nodes 3"],
    predicted_m: Float[Array, "nodes 3"],
    previous_accel: Float[Array, "nodes 3"],
    model: SolidModel,
    time_step_s: Float[Array, ""],
) -> Float[Array, "nodes 3"]:
    """How far a guess for the next displacements is from obeying Newton's law, in newtons.

    Newmark's average-acceleration method ties the next acceleration to the next
    displacements,
        aₙ₊₁ = 4/Δt² · (uₙ₊₁ - uₙ - Δt·vₙ) - aₙ,
    with predicted_m = uₙ + Δt·vₙ. The residual M·aₙ₊₁ - f(uₙ₊₁) is zero at the right
    uₙ₊₁; Newton's method drives it there (newmark_step.py). Held nodes give zero.
    Source: Hughes (2000), section 9.1.
    """
    masses = model.masses_kg[:, None]
    next_accel = 4 / time_step_s**2 * (displacements_m - predicted_m) - previous_accel
    forces = solid_forces(displacements_m, model)
    return model.free * (masses * next_accel - forces)
