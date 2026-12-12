from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.axis_compressions import axis_compressions
from fem_study.solid.displacement_gradients import displacement_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def felt_point_compressions(
    displacements_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    axes: Float[Array, "elements points 3 3"],
) -> Float[Array, "elements points 3"]:
    """How much the felt is squeezed along its three axes at every Gauss point (no unit).

    Used after each time step converges, to update the felt's memory (updated_memory.py).
    """
    strains = green_lagrange_strain(displacement_gradients(displacements_m, geometry))
    return axis_compressions(strains, axes)
