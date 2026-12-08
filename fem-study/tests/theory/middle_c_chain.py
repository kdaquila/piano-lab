"""Middle C's derived quantities, worked through the theory chain, for the tests to share."""

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, YOUNG_MODULUS_PA
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.bending_stiffness import bending_stiffness
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.linear_density import linear_density
from fem_study.theory.second_moment_of_area import second_moment_of_area
from fem_study.theory.wave_speed import wave_speed


def middle_c_linear_density() -> float:
    """Middle C's mass per metre μ, in kg/m."""
    return linear_density(DENSITY_KG_PER_M3, cross_section_area(DIAMETER_M))


def middle_c_wave_speed() -> float:
    """Middle C's wave speed c, in m/s."""
    return wave_speed(TENSION_N, middle_c_linear_density())


def middle_c_bending_stiffness() -> float:
    """Middle C's bending stiffness EI, in N·m²."""
    return bending_stiffness(YOUNG_MODULUS_PA, second_moment_of_area(DIAMETER_M))
