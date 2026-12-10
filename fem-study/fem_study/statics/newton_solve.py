import time
from collections.abc import Callable

import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped
from scipy.linalg import cho_solve_banded, cholesky_banded

# Each solve's free unknowns: the forces and displacements of every free node.
Field = Float[Array, "nodes 3"]


@jaxtyped(typechecker=beartype)
def newton_solve(
    displacements_m: Field,
    energy: Callable[[Field], Float[Array, ""]],
    forces: Callable[[Field], Field],
    stiffness: Callable[[Field], Float[np.ndarray, "band unknowns"]],
    tolerance_n: float,
    max_updates: int = 30,
) -> tuple[Field, int, float]:
    """Find where the forces balance, by Newton's method: the resting state, in metres.

    At each update, the energy landscape is replaced by its quadratic bowl at the current
    displacements, and the bowl's bottom is found exactly: K·Δu = f, with K the stiffness
    (stored as its band, statics/banded_stiffness.py) and f the out-of-balance forces.
    K is solved by banded Cholesky factorisation, which works only while K is positive
    definite, as it is for a taut wire at rest on its supports; otherwise scipy raises.
    A line search then steps along Δu only as far as the total energy falls (halving the
    step until it does, the Armijo rule), so a contact switching on or off can't throw the
    wire somewhere worse. Stops when no free node is pushed by more than tolerance_n, or
    after max_updates. Returns the displacements, the updates taken and the largest force.
    Sources: Nocedal and Wright, "Numerical Optimization", 2nd ed. (2006), sections 3.1
    and 3.5; LAPACK's dpbtrf/dpbtrs through scipy.linalg.
    """
    u = displacements_m
    began = time.perf_counter()
    worst = float("inf")
    for update in range(max_updates + 1):
        f = forces(u)
        worst = float(jnp.max(jnp.abs(f)))
        print(
            f"  update {update}: largest force {worst:.3e} N, {time.perf_counter() - began:.0f} s"
        )
        if worst < tolerance_n or update == max_updates:
            return u, update, worst
        factor = cholesky_banded(stiffness(u), overwrite_ab=True, lower=False)
        step = jnp.asarray(cho_solve_banded((factor, False), np.asarray(f).ravel()))
        step = step.reshape(u.shape)
        start, slope, alpha = float(energy(u)), float(jnp.sum(f * step)), 1.0
        trial = u + step
        while float(energy(trial)) - start > -1e-4 * alpha * slope + 1e-12 * abs(start):
            if alpha < 1e-6:
                raise RuntimeError("the line search found no step that lowers the energy")
            alpha /= 2
            trial = u + alpha * step
        u = trial
        if alpha < 1:
            print(f"    line search took {alpha:.3g} of the step")
    return u, max_updates, worst
