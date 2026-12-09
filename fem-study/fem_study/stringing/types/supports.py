from dataclasses import dataclass


@dataclass(frozen=True)
class Supports:
    """Where the rigid supports sit and their shapes, in strung coordinates, in metres.

    x along the wire from the agraffe's bearing point toward the bridge, y sideways, z up.
    Plain numbers only, so JAX can treat the supports as fixed settings of a compiled
    function (a frozen dataclass of floats is hashable).
      - The agraffe: a hole along x, with rounded edges at both faces.
      - The bridge top: a bar along y whose cross-section is a stadium (a flat top with a
        rounded front and back edge): every point within bridge_edge_radius_m of the line
        from (bridge_start_x_m, bridge_line_z_m) to (bridge_end_x_m, bridge_line_z_m).
      - Two bridge pins: upright cylinders.
    """

    # The agraffe's two faces along x, its hole's axis height, hole radius and edge rounding.
    agraffe_start_x_m: float
    agraffe_end_x_m: float
    agraffe_axis_z_m: float
    agraffe_hole_radius_m: float
    agraffe_edge_radius_m: float
    # The bridge top: the ends and height of its stadium's centre line, and its rounding.
    bridge_start_x_m: float
    bridge_end_x_m: float
    bridge_line_z_m: float
    bridge_edge_radius_m: float
    # The bridge pins' axes (x, y) and their radius.
    front_pin_x_m: float
    front_pin_y_m: float
    back_pin_x_m: float
    back_pin_y_m: float
    pin_radius_m: float
