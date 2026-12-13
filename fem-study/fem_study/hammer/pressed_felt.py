import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped
from scipy.sparse.linalg import spsolve

from fem_study.hammer.drop_energy import drop_energy
from fem_study.hammer.drop_gradient import drop_gradient
from fem_study.hammer.drop_stiffness import drop_stiffness
from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def pressed_felt(
    guess: Float[Array, " unknowns"],
    travel_m: float,
    model: DropModel,
    face_height_m: float,
    tolerance_n: float,
) -> Float[Array, " unknowns"]:
    """The felt at rest with the head pushed travel_m up into the face, by Newton's method.

    The head's travel w (the last unknown) is held at travel_m; the felt's unknowns are
    solved so every free force balances, to tolerance_n. The felt has no memory here
    (nothing carried, the whole squeeze counted): it's the felt's instant elastic response,
    the hammer's force-compression curve for a squeeze too quick to relax. Felt squeezed a
    little is very soft (stress ∝ cᵖ with p near 4), so each Newton update is halved until
    the potential falls (an Armijo line search), which keeps Newton from overshooting.
    Source: Nocedal and Wright, "Numerical Optimization" (2006), section 3.1.
    """
    q = guess.at[-1].set(travel_m)
    carried = jnp.zeros(model.axes.shape, dtype=q.dtype)
    for _ in range(200):
        gradient = np.asarray(
            drop_gradient(q, model, carried, 1.0, face_height_m), dtype=np.float64
        )[:-1]
        if float(np.max(np.abs(gradient))) < tolerance_n:
            return q
        stiffness = drop_stiffness(q, model, carried, 1.0, face_height_m, False)[:-1, :-1]
        step = jnp.asarray(spsolve(stiffness.tocsc(), -gradient))
        start = float(drop_energy(q, model, carried, 1.0, face_height_m))
        slope = float(gradient @ np.asarray(step))
        alpha = 1.0
        trial = q
        while alpha > 1e-6:
            trial = q.at[:-1].add(alpha * step)
            fall = float(drop_energy(trial, model, carried, 1.0, face_height_m)) - start
            if fall <= 1e-4 * alpha * slope + 1e-14 * abs(start):
                break
            alpha /= 2
        q = trial
    raise RuntimeError(f"the pressed felt didn't settle at {travel_m * 1e3:.3f} mm")
