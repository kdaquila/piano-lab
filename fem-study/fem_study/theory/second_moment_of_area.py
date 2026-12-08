import math


def second_moment_of_area(diameter_m: float) -> float:
    """The second moment of area I of a round wire's cross-section, in metres to the fourth.

    I = ∫ y² dA = π d⁴ / 64: how strongly the cross-section's shape resists bending, the
    outermost fibres counting most. Times Young's modulus it gives the bending stiffness EI,
    the M = EI κ between bending moment and curvature.
    Source: Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed. (1998), ch. 2.
    """
    return math.pi * diameter_m**4 / 64
