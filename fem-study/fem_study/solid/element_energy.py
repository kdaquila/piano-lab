import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.st_venant_kirchhoff_energy_density import (
    st_venant_kirchhoff_energy_density,
)


@jaxtyped(typechecker=beartype)
def element_energy(
    displacements_m: Float[Array, "27 3"],
    shape_gradients: Float[Array, "points 27 3"],
    point_volumes: Float[Array, " points"],
    lame_lambda_pa: float,
    shear_modulus_pa: float,
) -> Float[Array, ""]:
    """The elastic energy stored in one element with its 27 nodes displaced so, in joules.

    The same sum as solid/strain_energy.py, U_e = Σ_points W(E)·V_point, for one element
    on its own, so its second derivative (the element's stiffness) is a small 81×81 matrix.
    """
    h = jnp.einsum("ni,qnj->qij", displacements_m, shape_gradients)
    density = st_venant_kirchhoff_energy_density(
        green_lagrange_strain(h), lame_lambda_pa, shear_modulus_pa
    )
    return jnp.sum(density * point_volumes)
