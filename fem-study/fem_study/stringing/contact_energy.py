import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.node_contact_energies import node_contact_energies
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def contact_energy(
    displacements_m: Float[Array, "nodes 3"], contact: ContactModel
) -> Float[Array, " 4"]:
    """The energy stored in contact with each support, in joules: agraffe, bridge, pins.

    A penalty method: wherever a surface node has gone into a support by an overlap d, a
    stiff spring pushes it out, with pressure p = k·d over the node's share of the surface,
    so the energy is Σ ½·k·A·d² (stringing/node_contact_energies.py, summed over the
    surface nodes). Its derivative (by JAX, like the steel's) is the contact force,
    pointing straight out of the support's surface: frictionless. The overlap that remains
    is small when k is large; k = E / r, with r the wire's radius, lets a force of 10 N
    through one node's patch overlap by about 1 µm.
    Source: Wriggers, "Computational Contact Mechanics", 2nd ed. (2006), section 2.1.4.
    """
    per_node = jax.vmap(
        lambda u, x, a: node_contact_energies(u, x, a, contact.supports, contact.stiffness_pa_per_m)
    )(displacements_m[contact.nodes], contact.slack_positions_m, contact.areas_m2)
    return jnp.sum(per_node, axis=0)
