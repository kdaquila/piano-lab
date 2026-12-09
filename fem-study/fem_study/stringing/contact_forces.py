import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stringing.contact_energy import contact_energy
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def contact_forces(
    displacements_m: Float[Array, "nodes 3"], contact: ContactModel
) -> Float[Array, "nodes 3"]:
    """The supports' push on each node of the wire, in newtons; zero where nothing touches.

    f = -∂(Σ contact energy)/∂u, by jax.grad, always in 64-bit: overlaps of a micrometre
    on positions of tenths of a metre need the digits.
    """
    gradient = jax.grad(lambda u: jnp.sum(contact_energy(u, contact)))(displacements_m)
    return -gradient
