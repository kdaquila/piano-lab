import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.displacement_gradients import displacement_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def section_forces(
    displacements_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    lame_lambda_pa: float,
    shear_modulus_pa: float,
    element_lengths_m: Float[Array, " elements"],
    cells_per_slice: int,
) -> Float[Array, "slices 3"]:
    """The force the wire carries through its cross-section in the middle of each slice, in N.

    Cutting the wire across a slice's middle, the steel on one side pulls on the other with
    the first Piola stress P = F·S (S = λ tr(E) I + 2μE) times the slack area:
        force = Σ P·e_x · dA over the cut.
    The cut is the slice's middle Gauss-point layer (ζ = 0), whose points stand for areas
    V_point / (w_ζ·h/2), with w_ζ = 8/9 and h the element's slack length. For a tensioned
    wire its size is the tension, and its direction is the wire's.
    Source: Bonet and Wood (2008), equations 5.33 and 6.21.
    """
    h = displacement_gradients(displacements_m, geometry)
    e = green_lagrange_strain(h)
    eye = jnp.eye(3, dtype=h.dtype)
    trace = jnp.trace(e, axis1=-2, axis2=-1)[..., None, None]
    s = lame_lambda_pa * trace * eye + 2 * shear_modulus_pa * e
    p = (eye + h) @ s
    middle = slice(9, 18)  # Gauss points with ζ = 0 (gauss_points_3x3x3 orders ζ slowest)
    areas = geometry.point_volumes[:, middle] / (8 / 9 * element_lengths_m[:, None] / 2)
    per_element = jnp.einsum("eqi,eq->ei", p[:, middle, :, 0], areas)
    return per_element.reshape(-1, cells_per_slice, 3).sum(axis=1)
