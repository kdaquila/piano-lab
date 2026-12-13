import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.felt.types.felt_law import FeltLaw
from fem_study.hammer.felt_point_axes import felt_point_axes
from fem_study.hammer.outer_face_areas import outer_face_areas
from fem_study.hammer.types.drop_model import DropModel
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.solid.reference_geometry import reference_geometry


@jaxtyped(typechecker=beartype)
def drop_model(
    mesh: WireMesh,
    head_radius_m: float,
    felt_thickness_m: float,
    law: FeltLaw,
    felt_density_kg_per_m3: float,
    quarter_mass_kg: float,
    penalty_pa_per_m: float,
) -> DropModel:
    """The drop test's model of a quarter felt (felt_quarter_mesh.py) on a rigid head.

    The felt's inner face (radius R round the half-round, x = R down the legs) is glued to
    the head, so it moves only up and down, with the head's travel w. Nodes on the planes
    x = 0 and y = 0 are held across them. The head's mass is what the quarter hammer weighs,
    quarter_mass_kg, less the felt's; it sits on w along with the glued nodes' shares.
    """
    x, y, z = mesh.nodes_m.T
    size = np.where(z > 0, np.hypot(x, z), x)
    inner = np.isclose(size, head_radius_m, rtol=1e-9)
    outer = np.isclose(size, head_radius_m + felt_thickness_m, rtol=1e-9)
    held = np.zeros(mesh.nodes_m.shape, dtype=bool)
    held[:, 0] = np.isclose(x, 0.0, atol=1e-12) | inner
    held[:, 1] = np.isclose(y, 0.0, atol=1e-12) | inner
    free_count = int(np.sum(~held[:, :2])) + int(np.sum(~inner))
    slots = np.full(mesh.nodes_m.shape, free_count + 1, dtype=np.int64)
    masses = lumped_masses(mesh, felt_density_kg_per_m3)
    unknown_masses = np.zeros(free_count + 1)
    count = 0
    for n in range(len(mesh.nodes_m)):
        for axis in range(3):
            if axis == 2 and inner[n]:
                slots[n, 2] = free_count
            elif not held[n, axis]:
                slots[n, axis] = count
                unknown_masses[count] = masses[n]
                count += 1
    unknown_masses[free_count] = masses[inner].sum() + quarter_mass_kg - masses.sum()
    areas = outer_face_areas(mesh, outer)
    touching = np.flatnonzero((areas > 0) & (z > 0))
    return DropModel(
        geometry=reference_geometry(mesh),
        axes=jnp.asarray(felt_point_axes(mesh)),
        slots=jnp.asarray(slots),
        masses_kg=jnp.asarray(unknown_masses),
        contact_nodes=jnp.asarray(touching),
        contact_areas_m2=jnp.asarray(areas[touching]),
        contact_heights_m=jnp.asarray(z[touching]),
        law=law,
        penalty_pa_per_m=penalty_pa_per_m,
    )
