from fem_study.stringing.middle_c_path_vertices import middle_c_path_vertices
from fem_study.stringing.types.supports import Supports
from fem_study.strings.middle_c import DIAMETER_M
from fem_study.strings.middle_c_layout import (
    AGRAFFE_EDGE_RADIUS_M,
    AGRAFFE_HOLE_DIAMETER_M,
    AGRAFFE_OVERHANG_M,
    BRIDGE_EDGE_RADIUS_M,
    BRIDGE_FRONT_OVERHANG_M,
    BRIDGE_PIN_DIAMETER_M,
)


def middle_c_supports() -> Supports:
    """Middle C's agraffe, bridge top and bridge pins, placed so the wire's path touches each.

    The wire's centre line runs along the path (stringing/middle_c_path_vertices.py), so
    each support sits one wire radius plus its own away from it, on the side the bend
    presses the wire toward: the hole's bottom at the agraffe (tension pulls the wire down
    there), the bridge top under the wire, the front pin on its -y side, the back pin on
    its +y side.
    """
    v = middle_c_path_vertices()
    wire_r = DIAMETER_M / 2
    hole_r = AGRAFFE_HOLE_DIAMETER_M / 2
    pin_r = BRIDGE_PIN_DIAMETER_M / 2
    return Supports(
        agraffe_start_x_m=float(v[1, 0]),
        agraffe_end_x_m=AGRAFFE_OVERHANG_M,
        agraffe_axis_z_m=hole_r - wire_r,
        agraffe_hole_radius_m=hole_r,
        agraffe_edge_radius_m=AGRAFFE_EDGE_RADIUS_M,
        bridge_start_x_m=float(v[2, 0]) - BRIDGE_FRONT_OVERHANG_M,
        bridge_end_x_m=float(v[3, 0]),
        bridge_line_z_m=-wire_r - BRIDGE_EDGE_RADIUS_M,
        bridge_edge_radius_m=BRIDGE_EDGE_RADIUS_M,
        front_pin_x_m=float(v[2, 0]),
        front_pin_y_m=float(v[2, 1]) - wire_r - pin_r,
        back_pin_x_m=float(v[3, 0]),
        back_pin_y_m=float(v[3, 1]) + wire_r + pin_r,
        pin_radius_m=pin_r,
    )
