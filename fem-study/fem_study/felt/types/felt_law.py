from dataclasses import dataclass

from beartype import beartype
from jaxtyping import jaxtyped


@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class FeltLaw:
    """The numbers that define one felt in the felt law (felt/felt_step_energy.py).

    Squeezing follows Stulov's hereditary law: a fast squeeze meets E_d·cᵖ, a slow one
    (1 - γ)·E_d·cᵖ, and in between the stress relaxes over τ₀. The squeeze is measured
    along the principal stretches, each on its own, so squeezing one direction doesn't
    push on the others (Poisson's ratio 0). Stretching and shear are plain elastic springs
    on the felt's three axes, and every principal stretch has a small elastic spring E₀ both
    ways, so no direction is ever without stiffness.
    Sources: Kartofelev and Stulov, Acta Mech. 225, 3103–3113 (2014), eq. (10);
    Storåkers, J. Mech. Phys. Solids 34 (1986).
    """

    # E_d, the fast-loading Young's modulus in compression, in pascals.
    instant_modulus_pa: float
    # p, the exponent of compression; 1 or more, so the stiffness starts at zero smoothly.
    exponent: float
    # γ, the hereditary amplitude, between 0 (elastic) and 1.
    hereditary_amplitude: float
    # τ₀, the relaxation time, in seconds.
    relaxation_time_s: float
    # Young's modulus in tension, in pascals.
    tension_modulus_pa: float
    # Shear modulus, in pascals.
    shear_modulus_pa: float
    # E₀, the felt's small-strain modulus along every principal stretch, both ways, in
    # pascals. Stulov's E_d·cᵖ has no stiffness at c = 0; E₀ keeps the felt stiff there.
    base_modulus_pa: float
