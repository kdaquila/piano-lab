from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.felt_element_energy import felt_element_energy
from fem_study.felt.types.felt_law import FeltLaw


@partial(jax.jit, static_argnames=("law", "fraction"))
@jaxtyped(typechecker=beartype)
def felt_element_stiffnesses(
    displacements_m: Float[Array, "elements 27 3"],
    shape_gradients: Float[Array, "elements points 27 3"],
    point_volumes: Float[Array, "elements points"],
    axes: Float[Array, "elements points 3 3"],
    carried_pa: Float[Array, "elements points 3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, "elements 81 81"]:
    """Each felt element's stiffness for this time step: its potential's curvature, in N/m.

    K_e = ∂²Π_e/∂u∂u by jax.hessian of felt_element_energy, with the 81 unknowns ordered
    node by node, x, y, z within each node, as statics/element_stiffnesses.py does for steel.
    """
    curvature = jax.hessian(
        lambda flat, gradients, volumes, point_axes, carried: felt_element_energy(
            flat.reshape(27, 3), gradients, volumes, point_axes, carried, law, fraction
        )
    )
    flat = displacements_m.reshape(-1, 81)
    return jax.vmap(curvature)(flat, shape_gradients, point_volumes, axes, carried_pa)
