import time

import jax.numpy as jnp
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.stepping.conjugate_gradient import conjugate_gradient
from fem_study.stepping.explicit_step import State
from fem_study.stepping.newmark_residual import newmark_residual
from fem_study.stepping.newmark_tangent_product import newmark_tangent_product
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def newmark_step(
    state: State,
    model: SolidModel,
    time_step_s: float,
    tolerance: float,
    verbose: bool = False,
) -> tuple[State, int, int]:
    """One implicit time step; also returns the Newton and conjugate-gradient iterations used.

    Newmark's average-acceleration method (β = ¼, γ = ½): stable for any Δt, so the step is
    chosen for accuracy alone, not by the smallest element. The price: the next displacements
    must satisfy newmark_residual = 0, found by Newton's method, each Newton update solving
    (4M/Δt² + K)·δ = -residual by conjugate gradients. Converged when the residual falls
    below `tolerance` times the largest force in the wire. With verbose, prints each
    Newton update's residual, iterations and time as it goes. Then
        vₙ₊₁ = vₙ + ½Δt·(aₙ + aₙ₊₁).
    Source: Hughes (2000), section 9.1.
    """
    began = time.perf_counter()
    displacements, velocities, accel = state
    dt = jnp.asarray(time_step_s, dtype=displacements.dtype)
    predicted = displacements + dt * velocities
    guess = predicted + 0.25 * dt**2 * accel  # as if the acceleration stayed the same
    masses = model.masses_kg[:, None]
    scale = float(jnp.max(jnp.abs(masses * accel))) + 1e-30
    inverse_diagonal = model.free * dt**2 / (4 * masses)
    newton, cg_total = 0, 0
    for newton in range(1, 21):
        residual = newmark_residual(guess, predicted, accel, model, dt)
        if float(jnp.max(jnp.abs(residual))) <= tolerance * scale:
            break
        correction, cg = conjugate_gradient(
            lambda v, at=guess: newmark_tangent_product(at, v, model, dt),
            -residual,
            inverse_diagonal,
            tolerance,
            2000,
        )
        guess = guess + correction
        cg_total += cg
        if verbose:
            size = float(jnp.max(jnp.abs(residual))) / scale
            took = time.perf_counter() - began
            print(f"  Newton {newton}: residual {size:.1e}, CG {cg}, {took:.1f} s")
    next_accel = 4 / dt**2 * (guess - predicted) - accel
    next_velocities = velocities + 0.5 * dt * (accel + next_accel)
    return (guess, next_velocities, next_accel), newton, cg_total
