import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped
from scipy.linalg import cho_solve_banded

from fem_study.stepping.explicit_step import State
from fem_study.stepping.newmark_residual import newmark_residual
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def newmark_banded_step(
    state: State,
    model: SolidModel,
    time_step_s: float,
    factor: Float[np.ndarray, "band unknowns"],
    tolerance: float,
    max_solves: int = 20,
) -> tuple[State, int]:
    """One implicit time step, solved with a stored factor; also returns the solves it used.

    The same Newmark average-acceleration step as stepping/newmark_step.py (β = ¼, γ = ½,
    stable for any Δt), but each Newton correction is found by a direct solve with a
    Cholesky factor of 4M/Δt² + K made earlier (stepping/newmark_factor.py), not by
    conjugate gradients. Reusing one factor for every correction and step is "modified
    Newton": each correction is cheap (two triangular solves through the band), and the
    factor being slightly out of date only slows convergence a little. Converged when the
    residual falls below `tolerance` times the largest inertial force M·a. Then
        vₙ₊₁ = vₙ + ½Δt·(aₙ + aₙ₊₁).
    Sources: Hughes (2000), section 9.1; Nocedal and Wright (2006), section 3.4.
    """
    displacements, velocities, accel = state
    dt = jnp.asarray(time_step_s, dtype=displacements.dtype)
    predicted = displacements + dt * velocities
    guess = predicted + 0.25 * dt**2 * accel  # as if the acceleration stayed the same
    scale = float(jnp.max(jnp.abs(model.masses_kg[:, None] * accel))) + 1e-30
    solves = 0
    while solves < max_solves:
        residual = newmark_residual(guess, predicted, accel, model, dt)
        if float(jnp.max(jnp.abs(residual))) <= tolerance * scale:
            break
        correction = cho_solve_banded(
            (factor, False), -np.asarray(residual, dtype=np.float64).ravel()
        )
        guess = guess + jnp.asarray(correction).reshape(guess.shape)
        solves += 1
    next_accel = 4 / dt**2 * (guess - predicted) - accel
    next_velocities = velocities + 0.5 * dt * (accel + next_accel)
    return (guess, next_velocities, next_accel), solves
