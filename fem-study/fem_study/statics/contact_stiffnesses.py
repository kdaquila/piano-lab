import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.node_contact_energies import node_contact_energies
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def contact_stiffnesses(
    displacements_m: Float[Array, "nodes 3"], contact: ContactModel
) -> Float[Array, "surface 3 3"]:
    """Each surface node's contact stiffness at these displacements, a 3×3 block, in N/m.

    The curvature of the node's contact energy (stringing/node_contact_energies.py), by
    jax.hessian. Zero for a node not touching anything; k·A·n⊗n for one pressed flat into
    a support with outward normal n, plus a curvature term where the support is round.
    """
    curvature = jax.hessian(
        lambda u, x, a: jnp.sum(
            node_contact_energies(u, x, a, contact.supports, contact.stiffness_pa_per_m)
        )
    )
    return jax.vmap(curvature)(
        displacements_m[contact.nodes], contact.slack_positions_m, contact.areas_m2
    )
