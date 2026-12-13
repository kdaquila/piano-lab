import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.types.felt_law import FeltLaw
from fem_study.solid.green_lagrange_strain import green_lagrange_strain


@jaxtyped(typechecker=beartype)
def felt_element_energy(
    displacements_m: Float[Array, "27 3"],
    shape_gradients: Float[Array, "points 27 3"],
    point_volumes: Float[Array, " points"],
    axes: Float[Array, "points 3 3"],
    carried_pa: Float[Array, "points 3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, ""]:
    """The step potential of one felt element with its 27 nodes displaced so, in joules.

    The same sum as felt_step_energy.py, for one element on its own, so its second
    derivative (the element's stiffness) is a small 81×81 matrix.
    """
    h = jnp.einsum("ni,qnj->qij", displacements_m, shape_gradients)
    density = step_energy_density(green_lagrange_strain(h), axes, carried_pa, law, fraction)
    return jnp.sum(density * point_volumes)
