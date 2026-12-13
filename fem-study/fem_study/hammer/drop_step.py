import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped
from scipy.sparse import diags_array
from scipy.sparse.linalg import spsolve

from fem_study.hammer.drop_energy import drop_energy
from fem_study.hammer.drop_gradient import drop_gradient
from fem_study.hammer.drop_stiffness import drop_stiffness
from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def drop_step(
    target: Float[np.ndarray, " unknowns"],
    masses_kg: Float[np.ndarray, " unknowns"],
    model: DropModel,
    carried_pa: Float[Array, "elements points 3 3"],
    fraction: float,
    face_height_m: float,
    time_step_s: float,
    tolerance_n: float,
) -> Float[np.ndarray, " unknowns"] | None:
    """One Newmark step's unknowns, found by minimising its potential; None if it fails.

    Newmark's average-acceleration step is the minimum of
        Φ(q) = Π(q) + (2/Δt²)·Σ m·(q - q̃)²,
    with Π the drop's step potential (drop_energy.py) and q̃ = q + Δt·v + Δt²/4·a the
    target (the step's inertia pulls q toward it). ∂Φ/∂q = 0 is the step's force balance.
    Each Newton update is halved until Φ falls (an Armijo line search): felt stiffens as
    cᵖ, so a full update can land deep in the steep part and the next ones then crawl back
    by a factor of about p each. Near the answer Φ's changes sink below its roundoff, so an
    update that at least halves the largest force left is taken as well. Far from the
    answer the felt can be squeezed so hard that the exact stiffness has negative
    curvature and its update points uphill; then the update is solved again with each
    element's negative curvature clamped to zero (downhill_stiffnesses.py), which always
    points downhill. A loud blow's first steps into the felt can take some 50 damped
    updates before Newton's fast finish. Gives up (None) after 200 updates.
    Sources: Kane, Marsden, Ortiz and West, "Variational integrators and the Newmark
    algorithm" (2000); Nocedal and Wright, "Numerical Optimization" (2006),
    section 3.1.
    """
    dt, face = time_step_s, face_height_m
    inertia = 4 * masses_kg / dt**2
    inertia_matrix = diags_array(inertia)

    q = target.copy()
    start = float(drop_energy(jnp.asarray(q), model, carried_pa, fraction, face))
    for _ in range(200):
        gradient = np.asarray(
            drop_gradient(jnp.asarray(q), model, carried_pa, fraction, face), dtype=np.float64
        )
        residual = inertia * (q - target) + gradient
        if float(np.max(np.abs(residual))) < tolerance_n:
            return q
        stiffness = drop_stiffness(jnp.asarray(q), model, carried_pa, fraction, face, False)
        update = -np.asarray(spsolve((stiffness + inertia_matrix).tocsc(), residual))
        slope = float(residual @ update)
        if not slope < 0:
            stiffness = drop_stiffness(jnp.asarray(q), model, carried_pa, fraction, face, True)
            update = -np.asarray(spsolve((stiffness + inertia_matrix).tocsc(), residual))
            slope = float(residual @ update)
        alpha = 1.0
        while alpha > 1e-8:
            trial = q + alpha * update
            felt = float(drop_energy(jnp.asarray(trial), model, carried_pa, fraction, face))
            value = felt + 0.5 * float(inertia @ (trial - target) ** 2)
            if value <= start + 1e-4 * alpha * slope:
                break
            pull = drop_gradient(jnp.asarray(trial), model, carried_pa, fraction, face)
            left = inertia * (trial - target) + np.asarray(pull, dtype=np.float64)
            if float(np.max(np.abs(left))) <= 0.5 * float(np.max(np.abs(residual))):
                break
            alpha /= 2
        else:
            return None
        q, start = trial, value
    return None
