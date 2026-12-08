import math


def inharmonicity(bending_stiffness_n_m2: float, tension_n: float, length_m: float) -> float:
    """The inharmonicity coefficient B: how far the wire's stiffness pushes its partials sharp.

    Dimensionless. B = π² EI / (T L²): the bending stiffness EI (theory/bending_stiffness.py)
    against the tension T, for a wave fitting one half-wavelength in the speaking length L.
    Partial n of a string pinned at both ends then sits at n · f0 · √(1 + B n²)
    (theory/stiff_string_partial.py).
    Source: Fletcher, "Normal vibration frequencies of a stiff piano string", JASA 36(1), 1964.
    """
    return math.pi**2 * bending_stiffness_n_m2 / (tension_n * length_m**2)
