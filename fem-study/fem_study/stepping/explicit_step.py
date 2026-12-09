from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.accelerations import accelerations
from fem_study.stepping.types.solid_model import SolidModel

State = tuple[Float[Array, "nodes 3"], Float[Array, "nodes 3"], Float[Array, "nodes 3"]]


@jaxtyped(typechecker=beartype)
def explicit_step(state: State, model: SolidModel, time_step_s: float) -> State:
    """One explicit time step: positions, velocities and accelerations moved on by Δt.

    The central-difference method, in its "velocity Verlet" form:
        v_half = vₙ + ½Δt·aₙ
        xₙ₊₁ = xₙ + Δt·v_half
        aₙ₊₁ = M⁻¹ f(xₙ₊₁)
        vₙ₊₁ = v_half + ½Δt·aₙ₊₁
    One force evaluation per step, no equations to solve, and no energy drift over long
    runs; but it blows up if Δt exceeds 2/ω_max (stepping/stable_time_step.py).
    Source: Hughes (2000), section 9.1; Hairer, Lubich and Wanner, "Geometric Numerical
    Integration", 2nd ed. (2006), section I.1.4.
    """
    positions, velocities, accel = state
    half = velocities + 0.5 * time_step_s * accel
    new_positions = positions + time_step_s * half
    new_accel = accelerations(new_positions, model)
    return new_positions, half + 0.5 * time_step_s * new_accel, new_accel
