import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.types.supports import Supports


@jaxtyped(typechecker=beartype)
def support_gaps(
    points_m: Float[Array, "points 3"], supports: Supports
) -> Float[Array, "points 4"]:
    """How far each point is from each support's surface, in metres; negative if inside it.

    Columns: agraffe, bridge top, front pin, back pin. Points far from a support get a
    large positive gap.
      - Pin: distance from its upright axis minus its radius, r - R.
      - Bridge top: distance from its stadium's centre line minus the edge radius.
      - Agraffe: the wire must stay inside the hole, so gap = allowed radius - distance from
        the hole's axis. The allowed radius is the hole's, widening along a quarter circle
        of the edge radius at each face; outside the agraffe there's no limit. Measured
        across the hole, which is exact in its straight part and close at the rounded
        edges for the shallow angles a wire meets them at.
    Square roots are kept away from zero so their derivatives (the contact forces) stay finite.
    """
    x, y, z = points_m[:, 0], points_m[:, 1], points_m[:, 2]
    s = supports
    far = jnp.full_like(x, 1.0)

    along = jnp.clip(x, s.bridge_start_x_m, s.bridge_end_x_m)
    bridge = jnp.sqrt((x - along) ** 2 + (z - s.bridge_line_z_m) ** 2 + 1e-30)
    bridge = bridge - s.bridge_edge_radius_m

    e = s.agraffe_edge_radius_m
    into_edge = jnp.maximum(
        jnp.maximum(s.agraffe_start_x_m + e - x, x - (s.agraffe_end_x_m - e)), 0.0
    )
    widening = e - jnp.sqrt(jnp.maximum(e**2 - jnp.minimum(into_edge, e) ** 2, 1e-30))
    radius = jnp.sqrt(y**2 + (z - s.agraffe_axis_z_m) ** 2 + 1e-30)
    inside = (x >= s.agraffe_start_x_m) & (x <= s.agraffe_end_x_m)
    agraffe = jnp.where(inside, s.agraffe_hole_radius_m + widening - radius, far)

    front = jnp.sqrt((x - s.front_pin_x_m) ** 2 + (y - s.front_pin_y_m) ** 2 + 1e-30)
    back = jnp.sqrt((x - s.back_pin_x_m) ** 2 + (y - s.back_pin_y_m) ** 2 + 1e-30)
    front, back = front - s.pin_radius_m, back - s.pin_radius_m
    return jnp.stack([agraffe, bridge, front, back], axis=1)
