import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.support_gaps import support_gaps
from fem_study.stringing.types.supports import Supports


@jaxtyped(typechecker=beartype)
def node_contact_energies(
    displacement_m: Float[Array, " 3"],
    slack_position_m: Float[Array, " 3"],
    area_m2: Float[Array, ""],
    supports: Supports,
    stiffness_pa_per_m: float,
) -> Float[Array, " 4"]:
    """The energy one surface node stores in contact with each support, in joules.

    ½·k·A·d² for an overlap d into each support (agraffe, bridge top, front pin, back pin),
    zero where it doesn't touch (stringing/contact_energy.py explains the penalty law).
    One node at a time, so its stiffness is a small 3×3 block (statics/contact_stiffnesses.py).
    """
    point = (slack_position_m + displacement_m)[None, :]
    overlap = jnp.maximum(-support_gaps(point, supports)[0], 0.0)
    return 0.5 * stiffness_pa_per_m * area_m2 * overlap**2
