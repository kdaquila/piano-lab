import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.stiffness_product import stiffness_product
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def highest_frequency(
    displacements_m: Float[Array, "nodes 3"], model: SolidModel, iterations: int = 300
) -> float:
    """The mesh's highest natural angular frequency ω_max at these displacements, in rad/s.

    Power iteration on M⁻¹K: multiply a random direction by M⁻¹K over and over and it turns
    toward the fastest mode; the Rayleigh quotient vᵀKv / vᵀMv then gives ω². This mode is
    no musical vibration: it's a wave bouncing across the smallest element, far above
    hearing. It matters only because it sets the explicit step (stable_time_step.py).
    Power iteration approaches ω_max from below, so the caller keeps a safety margin.
    Source: Golub and Van Loan, "Matrix Computations", 4th ed. (2013), section 7.3.1.
    """
    masses = model.masses_kg[:, None]
    v = model.free * jax.random.normal(
        jax.random.key(0), displacements_m.shape, displacements_m.dtype
    )
    omega_squared = 0.0
    for _ in range(iterations):
        v = v / jnp.max(jnp.abs(v))  # rescale first: squaring could overflow 32-bit
        v = v / jnp.sqrt(jnp.sum(masses * v**2))
        kv = stiffness_product(displacements_m, v, model)
        omega_squared = float(jnp.sum(v * kv))
        v = kv / masses
    return omega_squared**0.5
