from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.accelerations import accelerations
from fem_study.stepping.types.solid_model import SolidModel

# A wire's state: each node's displacement from the slack wire (m), velocity (m/s) and
# acceleration (m/s²).
State = tuple[Float[Array, "nodes 3"], Float[Array, "nodes 3"], Float[Array, "nodes 3"]]


@jaxtyped(typechecker=beartype)
def explicit_step(state: State, model: SolidModel, time_step_s: float) -> State:
    """One explicit time step: displacements, velocities and accelerations moved on by Δt.

    The central-difference method, in its "velocity Verlet" form:
        v_half = vₙ + ½Δt·aₙ
        uₙ₊₁ = uₙ + Δt·v_half
        aₙ₊₁ = M⁻¹ f(uₙ₊₁)
        vₙ₊₁ = v_half + ½Δt·aₙ₊₁
    One force evaluation per step, no equations to solve, and no energy drift over long
    runs; but it blows up if Δt exceeds 2/ω_max (stepping/stable_time_step.py).
    Source: Hughes (2000), section 9.1; Hairer, Lubich and Wanner, "Geometric Numerical
    Integration", 2nd ed. (2006), section I.1.4.
    """
    displacements, velocities, accel = state
    half = velocities + 0.5 * time_step_s * accel
    new_displacements = displacements + time_step_s * half
    new_accel = accelerations(new_displacements, model)
    return new_displacements, half + 0.5 * time_step_s * new_accel, new_accel
