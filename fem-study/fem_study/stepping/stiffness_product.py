import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.internal_forces import internal_forces
from fem_study.stepping.types.solid_model import SolidModel


@jax.jit
@jaxtyped(typechecker=beartype)
def stiffness_product(
    positions_m: Float[Array, "nodes 3"], direction: Float[Array, "nodes 3"], model: SolidModel
) -> Float[Array, "nodes 3"]:
    """The stiffness K at these positions times a direction, in N per metre of the direction.

    K·v = -(d/dε) f(x + ε v) at ε = 0: how the forces change if the nodes move along v.
    jax.jvp computes it exactly for about the cost of two force evaluations, without ever
    building K (which would have about 200 million entries). Held nodes give zero.
    """
    _, change = jax.jvp(
        lambda x: internal_forces(x, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa),
        (positions_m,),
        (model.free * direction,),
    )
    return -model.free * change
