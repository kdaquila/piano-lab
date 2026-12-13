import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.stretch_tensor import stretch_tensor
from fem_study.solid.displacement_gradients import displacement_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def felt_point_stretches(
    displacements_m: Float[Array, "nodes 3"], geometry: ReferenceGeometry
) -> Float[Array, "elements points 3 3"]:
    """The felt's stretch tensor U = √(I + 2E) at every Gauss point (no unit).

    Used after each time step converges, for the instant squeeze stress that updates the
    felt's memory (squeeze_pk2_stress.py, updated_memory.py).
    """
    strains = green_lagrange_strain(displacement_gradients(displacements_m, geometry))
    return stretch_tensor(jnp.eye(3, dtype=strains.dtype) + 2 * strains)
