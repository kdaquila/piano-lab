import math

from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def step_fraction(law: FeltLaw, time_step_s: float) -> float:
    """How much of a squeeze made during one time step the felt resists at the step's end.

    a = 1 - γ + γ·e^(-Δt/2τ₀). The slow part (1 - γ) never relaxes; the fast part γ has
    relaxed by half a step on average. a is 1 for a step much shorter than τ₀ and 1 - γ
    for one much longer: within a step the felt is a spring of stiffness a·∂q/∂c.
    Source: Simo and Hughes, "Computational Inelasticity" (1998), section 10.3.2.
    """
    gamma = law.hereditary_amplitude
    return 1 - gamma + gamma * math.exp(-time_step_s / (2 * law.relaxation_time_s))
