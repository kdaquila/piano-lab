import math


def stiff_string_partial(
    ideal_string_frequency_hz: float, inharmonicity: float, partial_number: int
) -> float:
    """The frequency of partial n of a stiff string pinned at both ends, in hertz.

    fₙ = n · f0 · √(1 + B n²): the ideal string's n · f0 (theory/ideal_string_frequency.py),
    raised by the wire's bending stiffness through B (theory/inharmonicity.py). Exact for
    pinned ends, where sin(nπx/L) solves μ ∂²w/∂t² = T ∂²w/∂x² - EI ∂⁴w/∂x⁴.
    Source: Fletcher, "Normal vibration frequencies of a stiff piano string", JASA 36(1), 1964.
    """
    return (
        partial_number
        * ideal_string_frequency_hz
        * math.sqrt(1 + inharmonicity * partial_number**2)
    )
