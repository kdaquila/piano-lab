import math


def cross_section_area(diameter_m: float) -> float:
    """The area A of a round wire's cross-section, in square metres.

    A = π d² / 4. It sets the wire's mass per metre (ρA) and, later, its stretching stiffness EA.
    """
    return math.pi * diameter_m**2 / 4
