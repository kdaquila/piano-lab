import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def squeeze_stress_tangent(
    stretches: Float[Array, "*points 3 3"],
    stretches_change: Float[Array, "*points 3 3"],
    law: FeltLaw,
) -> Float[Array, "*points 3 3"]:
    """How the squeeze stress T (squeeze_stress.py) changes when U changes by dU, in pascals.

    T = Σₖ g(μₖ)·nₖnₖᵀ with g(μ) = E_d·max(1 - μ, 0)ᵖ is a function of the matrix U, so
    its change is the Daleckiĭ–Kreĭn formula: in U's eigenvector basis,
        dT'ᵢⱼ = dU'ᵢⱼ·(g(μᵢ) - g(μⱼ))/(μᵢ - μⱼ),
    and where two stretches are (nearly) equal the divided difference becomes the slope
    g'(μ) = -p·E_d·max(1 - μ, 0)ᵖ⁻¹. That limit keeps the felt's stiffness finite in
    unsqueezed felt, where all three stretches are 1.
    Source: Higham, "Functions of Matrices" (2008), theorem 3.11.
    """
    principal, directions = jnp.linalg.eigh(stretches)
    p, modulus = law.exponent, law.instant_modulus_pa
    squeeze = jnp.maximum(1 - principal, 0.0)
    values = modulus * squeeze**p
    gap = principal[..., :, None] - principal[..., None, :]
    close = jnp.abs(gap) < 1e-7
    middle = jnp.maximum(1 - 0.5 * (principal[..., :, None] + principal[..., None, :]), 0.0)
    slopes = -p * modulus * middle ** (p - 1)
    differences = (values[..., :, None] - values[..., None, :]) / jnp.where(close, 1.0, gap)
    weights = jnp.where(close, slopes, differences)
    turned = jnp.einsum("...ki,...kl,...lj->...ij", directions, stretches_change, directions)
    return jnp.einsum("...ik,...kl,...jl->...ij", directions, weights * turned, directions)
