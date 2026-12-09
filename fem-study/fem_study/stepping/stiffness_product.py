import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.solid_forces import solid_forces
from fem_study.stepping.types.solid_model import SolidModel


@jax.jit
@jaxtyped(typechecker=beartype)
def stiffness_product(
    displacements_m: Float[Array, "nodes 3"],
    direction: Float[Array, "nodes 3"],
    model: SolidModel,
) -> Float[Array, "nodes 3"]:
    """The stiffness K at these displacements times a direction, in N per metre of it.

    K·v = -(d/dε) f(u + ε v) at ε = 0: how the forces change if the nodes move along v.
    jax.jvp computes it exactly for about the cost of two force evaluations, without ever
    building K (which would have about 200 million entries). Held nodes give zero.
    """
    _, change = jax.jvp(
        lambda u: solid_forces(u, model), (displacements_m,), (model.free * direction,)
    )
    return -model.free * change
