import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.contact_energy import contact_energy
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def support_reactions(
    displacements_m: Float[Array, "nodes 3"], contact: ContactModel
) -> Float[Array, "4 3"]:
    """The total force the wire presses on each support with, in newtons (x, y, z).

    Rows: agraffe, bridge top, front pin, back pin. The derivative of each support's own
    contact energy (contact_energy.py) gives that support's push on every node; summed and
    reversed, it's the wire's push on the support (Newton's third law).
    """
    jacobian = jax.jacrev(contact_energy)(displacements_m, contact)  # (4, nodes, 3)
    return jacobian.sum(axis=1)
