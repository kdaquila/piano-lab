import math


def partial_stretch_cents(inharmonicity: float, partial_number: int) -> float:
    """How far a stiff string's partial n sits above the ideal string's n · f0, in cents.

    1200 · log₂(fₙ / (n f0)) = 600 · log₂(1 + B n²), with fₙ from theory/stiff_string_partial.py;
    the square root comes out of the logarithm as the factor ½. 100 cents is a semitone.
    """
    return 600 * math.log2(1 + inharmonicity * partial_number**2)
