import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped
from scipy.linalg import cholesky_banded

from fem_study.statics.banded_stiffness import banded_stiffness
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def newmark_factor(
    displacements_m: Float[Array, "nodes 3"],
    model: SolidModel,
    contact: ContactModel | None,
    time_step_s: float,
) -> Float[np.ndarray, "band unknowns"]:
    """The Cholesky factor of an implicit step's matrix, 4M/Δt² + K, as its upper band.

    Each Newton correction in an implicit step solves (4M/Δt² + K)·δ = -residual
    (stepping/newmark_residual.py). The mass term comes from the step tying acceleration
    to displacement; K is the stiffness at these displacements
    (statics/banded_stiffness.py). Factorising is the expensive part, so the factor is
    made once and reused for many corrections and steps (stepping/newmark_banded_step.py);
    while the wire vibrates about its strung shape K hardly changes, and a slightly stale
    factor costs only an extra correction or two, never a wrong answer.
    Source: Hughes (2000), section 9.1; LAPACK's dpbtrf through scipy.linalg.
    """
    band = banded_stiffness(displacements_m, model, contact)
    free = np.repeat(np.asarray(model.free)[:, 0] > 0.5, 3)
    inertia = np.repeat(4 * np.asarray(model.masses_kg) / time_step_s**2, 3)
    band[-1, free] += inertia[free]
    return cholesky_banded(band, overwrite_ab=True, lower=False)
