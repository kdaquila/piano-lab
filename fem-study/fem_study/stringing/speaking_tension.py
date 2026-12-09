import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.elements.element_lengths import element_lengths
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.section_forces import section_forces
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def speaking_tension(
    displacements_m: Float[Array, "nodes 3"],
    mesh: WireMesh,
    model: SolidModel,
    cells_per_slice: int = 12,
) -> Float[np.ndarray, " slices"]:
    """The tension in each slice of the wire, in newtons: the size of its section force.

    solid/section_forces.py, worked out in 64-bit whatever the model's precision, so the
    tension is read to well under a newton.
    """
    geometry = model.geometry
    full = type(geometry)(
        elements=geometry.elements,
        shape_gradients=geometry.shape_gradients.astype(jnp.float64),
        point_volumes=geometry.point_volumes.astype(jnp.float64),
    )
    forces = section_forces(
        displacements_m,
        full,
        model.lame_lambda_pa,
        model.shear_modulus_pa,
        jnp.asarray(element_lengths(mesh)),
        cells_per_slice,
    )
    return np.linalg.norm(np.asarray(forces), axis=1)
