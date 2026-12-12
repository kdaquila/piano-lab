from dataclasses import dataclass

from beartype import beartype
from jaxtyping import jaxtyped


@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class FeltLaw:
    """The numbers that define one felt in the felt law (felt/felt_step_energy.py).

    Squeezing follows Stulov's hereditary law: a fast squeeze meets E_d·cᵖ, a slow one
    (1 - γ)·E_d·cᵖ, and in between the stress relaxes over τ₀. Stretching and shear are
    plain elastic springs. Each of the felt's three axes is its own spring, so squeezing
    one axis doesn't push on the others (Poisson's ratio 0).
    Source: Kartofelev and Stulov, Acta Mech. 225, 3103–3113 (2014), eq. (10).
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
