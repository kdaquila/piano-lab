from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.element_energy import element_energy


@partial(jax.jit, static_argnames=("lame_lambda_pa", "shear_modulus_pa"))
@jaxtyped(typechecker=beartype)
def element_stiffnesses(
    displacements_m: Float[Array, "elements 27 3"],
    shape_gradients: Float[Array, "elements points 27 3"],
    point_volumes: Float[Array, "elements points"],
    lame_lambda_pa: float,
    shear_modulus_pa: float,
) -> Float[Array, "elements 81 81"]:
    """Each element's stiffness at these displacements: the curvature of its energy, in N/m.

    K_e = ∂²U_e/∂u∂u, by jax.hessian of element_energy (solid/element_energy.py), with the
    81 unknowns ordered node by node, x, y, z within each node. It includes the stiffness
    of the tension itself (the "geometric" stiffness that makes a taut string resist
    sideways motion), since it differentiates the exact energy.
    Source: Bonet and Wood (2008), chapter 9 (linearisation).
    """
    curvature = jax.hessian(
        lambda flat, gradients, volumes: element_energy(
            flat.reshape(27, 3), gradients, volumes, lame_lambda_pa, shear_modulus_pa
        )
    )
    flat = displacements_m.reshape(-1, 81)
    return jax.vmap(curvature)(flat, shape_gradients, point_volumes)
