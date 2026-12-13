from dataclasses import dataclass

from beartype import beartype
from jaxtyping import jaxtyped


@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class StulovHammer:
    """A whole hammer as Stulov models it: a mass on a hereditary felt spring.

    F = F₀·[uᵖ - (ε/τ₀)∫uᵖ(ξ)·e^((ξ-t)/τ₀) dξ], with the compression u in millimetres.
    Source: Stulov, "Experimental and computational studies of piano hammers",
    Acta Acust. 91, 1086–1097 (2005), eq. (6).
    """

    # F₀, the stiffness, in N/mm^p.
    stiffness_n_per_mm_p: float
    # p, the exponent.
    exponent: float
    # ε, the hereditary amplitude.
    hereditary_amplitude: float
    # τ₀, the relaxation time, in seconds.
    relaxation_time_s: float
    # m₀, the hammer's mass, in kilograms.
    mass_kg: float
