import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.deformation_gradients import deformation_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.st_venant_kirchhoff_energy_density import (
    st_venant_kirchhoff_energy_density,
)
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def strain_energy(
    positions_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    lame_lambda_pa: float,
    shear_modulus_pa: float,
) -> Float[Array, ""]:
    """The elastic energy stored in the whole wire with its nodes at these positions, in J.

    U = Σ_points W(E)·V_point: the energy density at every Gauss point times the slack
    volume it stands for. This one function is the whole elastic model; the forces are its
    derivative (solid/internal_forces.py).
    """
    strains = green_lagrange_strain(deformation_gradients(positions_m, geometry))
    density = st_venant_kirchhoff_energy_density(strains, lame_lambda_pa, shear_modulus_pa)
    return jnp.sum(density * geometry.point_volumes)
