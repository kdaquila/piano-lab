import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.support_gaps import support_gaps
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def contact_energy(
    displacements_m: Float[Array, "nodes 3"], contact: ContactModel
) -> Float[Array, " 4"]:
    """The energy stored in contact with each support, in joules: agraffe, bridge, pins.

    A penalty method: wherever a surface node has gone into a support by an overlap d, a
    stiff spring pushes it out, with pressure p = k·d over the node's share of the surface,
    so the energy is Σ ½·k·A·d². Its derivative (by JAX, like the steel's) is the contact
    force, pointing straight out of the support's surface: frictionless. The overlap that
    remains is small when k is large; k = E / r, with r the wire's radius, lets a force of
    10 N through one node's patch overlap by about 1 µm.
    Source: Wriggers, "Computational Contact Mechanics", 2nd ed. (2006), section 2.1.4.
    """
    points = contact.slack_positions_m + displacements_m[contact.nodes]
    overlap = jnp.maximum(-support_gaps(points, contact.supports), 0.0)
    springs = 0.5 * contact.stiffness_pa_per_m * contact.areas_m2[:, None]
    return jnp.sum(springs * overlap**2, axis=0)
