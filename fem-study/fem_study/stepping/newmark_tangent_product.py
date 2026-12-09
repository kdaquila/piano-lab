import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.stiffness_product import stiffness_product
from fem_study.stepping.types.solid_model import SolidModel


@jax.jit
@jaxtyped(typechecker=beartype)
def newmark_tangent_product(
    displacements_m: Float[Array, "nodes 3"],
    direction: Float[Array, "nodes 3"],
    model: SolidModel,
    time_step_s: Float[Array, ""],
) -> Float[Array, "nodes 3"]:
    """How the Newmark residual changes if the guess moves along a direction, in N per metre.

    (4M/Δt² + K)·v: the derivative of newmark_residual, which Newton's method needs. The
    mass term grows as the step shrinks; the stiffness term is stiffness_product.
    """
    masses = model.masses_kg[:, None]
    inertia = 4 / time_step_s**2 * masses * model.free * direction
    return inertia + stiffness_product(displacements_m, direction, model)
