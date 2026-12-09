from fem_study.materials.piano_wire import YOUNG_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.graded_boundaries import graded_boundaries
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.settings import (
    COARSE_ELEMENT_LENGTH_M,
    FINE_ELEMENT_LENGTH_M,
    FINE_ZONE_MARGIN_M,
    GROWTH_RATIO,
    INNER_SQUARE_FRACTION,
)
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.strings.middle_c import DIAMETER_M, LENGTH_M, TENSION_N
from fem_study.strings.middle_c_layout import (
    AGRAFFE_OVERHANG_M,
    AGRAFFE_THICKNESS_M,
    BRIDGE_PIN_SPACING_M,
    FRONT_LENGTH_M,
    REAR_LENGTH_M,
)
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.prestrain import prestrain


def middle_c_wire_mesh() -> WireMesh:
    """Middle C's whole wire, slack and straight, from the tuning pin to the hitch pin.

    Laid out as strung (strings/middle_c_layout.py), with fine elements where the agraffe
    and the bridge pins will touch it, then shrunk by 1 + ε0 (theory/prestrain.py) to the
    slack wire stringing will stretch back. The agraffe's bearing point stays at x = 0.
    """
    radius_m = DIAMETER_M / 2
    m = FINE_ZONE_MARGIN_M
    agraffe = (AGRAFFE_OVERHANG_M - AGRAFFE_THICKNESS_M - m, AGRAFFE_OVERHANG_M + m)
    bridge = (LENGTH_M - m, LENGTH_M + BRIDGE_PIN_SPACING_M + m)
    strung = graded_boundaries(
        -FRONT_LENGTH_M,
        LENGTH_M + REAR_LENGTH_M,
        (agraffe, bridge),
        FINE_ELEMENT_LENGTH_M,
        COARSE_ELEMENT_LENGTH_M,
        GROWTH_RATIO,
    )
    stretch = 1 + prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))
    section = o_grid_section(radius_m, INNER_SQUARE_FRACTION * radius_m)
    return extrude_section(section, strung / stretch)
