import math

from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def updated_memory(
    memory_pa: Float[Array, "*points 3"],
    instant_before_pa: Float[Array, "*points 3"],
    instant_after_pa: Float[Array, "*points 3"],
    law: FeltLaw,
    time_step_s: float,
) -> Float[Array, "*points 3"]:
    """The felt's remembered stress on each axis at the end of a time step, in pascals.

    Stulov's law σ = E_d·[cᵖ - (γ/τ₀)∫cᵖ(ξ)·e^((ξ-t)/τ₀) dξ], integrated by parts, is
    σ = (1 - γ)·q + H with τ₀·dH/dt + H = γ·τ₀·dq/dt: H is a stress that remembers recent
    squeezing and fades over τ₀. One step updates it exactly for q changing linearly:
        Hₙ₊₁ = e^(-Δt/τ₀)·Hₙ + γ·e^(-Δt/2τ₀)·(qₙ₊₁ - qₙ),
    which is stable for any Δt and second-order accurate.
    Sources: Kartofelev and Stulov, Acta Mech. 225 (2014), eqs. (2)–(3);
    Simo and Hughes, "Computational Inelasticity" (1998), section 10.3.2.
    """
    tau = law.relaxation_time_s
    gamma = law.hereditary_amplitude
    return math.exp(-time_step_s / tau) * memory_pa + gamma * math.exp(-time_step_s / (2 * tau)) * (
        instant_after_pa - instant_before_pa
    )
