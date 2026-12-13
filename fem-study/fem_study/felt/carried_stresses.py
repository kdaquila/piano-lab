import math

from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def carried_stresses(
    memory_pa: Float[Array, "*points 3 3"],
    instant_pa: Float[Array, "*points 3 3"],
    law: FeltLaw,
    time_step_s: float,
) -> Float[Array, "*points 3 3"]:
    """The part of the squeeze stress at the step's end fixed by the felt's past, in pascals.

    A tensor, like the memory and the instant stress, both paired with the strain E
    (squeeze_pk2_stress.py); the update acts on each entry alike.

    b = e^(-Δt/τ₀)·Hₙ - γ·e^(-Δt/2τ₀)·qₙ, from the memory Hₙ and instant stress qₙ at the
    step's start. The stress at the step's end is then a·q(cₙ₊₁) + b (step_fraction.py).
    Source: Simo and Hughes (1998), section 10.3.2.
    """
    tau = law.relaxation_time_s
    gamma = law.hereditary_amplitude
    return (
        math.exp(-time_step_s / tau) * memory_pa
        - gamma * math.exp(-time_step_s / (2 * tau)) * instant_pa
    )
