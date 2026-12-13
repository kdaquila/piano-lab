import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.types.felt_law import FeltLaw
from fem_study.solid.displacement_gradients import displacement_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def felt_step_energy(
    displacements_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    axes: Float[Array, "elements points 3 3"],
    carried_pa: Float[Array, "elements points 3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, ""]:
    """The felt's step potential with its nodes displaced so, in joules.

    Π = Σ_points Π(E)·V_point (step_energy_density.py), the felt's counterpart of the
    steel's strain_energy: its gradient gives the felt's nodal forces for this time step.
    """
    strains = green_lagrange_strain(displacement_gradients(displacements_m, geometry))
    density = step_energy_density(strains, axes, carried_pa, law, fraction)
    return jnp.sum(density * geometry.point_volumes)
