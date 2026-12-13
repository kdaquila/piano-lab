import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped
from scipy.sparse import coo_array, csc_array

from fem_study.felt.felt_element_stiffnesses import felt_element_stiffnesses
from fem_study.hammer.downhill_stiffnesses import downhill_stiffnesses
from fem_study.hammer.drop_displacements import drop_displacements
from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def drop_stiffness(
    unknowns: Float[Array, " unknowns"],
    model: DropModel,
    carried_pa: Float[Array, "elements points 3 3"],
    fraction: float,
    face_height_m: float,
    downhill: bool,
) -> csc_array:
    """∂²Π/∂q² of the drop test's step potential, in N/m, as a sparse matrix.

    Each element's 81×81 stiffness (felt/felt_element_stiffnesses.py) is added into the
    unknowns it touches through model.slots: a node glued to the head adds into the head's
    travel w, and held components (slot = number of unknowns) drop out. Each surface node
    past the face adds k·A on its own z. The same matrix as jax.hessian of drop_energy.py;
    downhill clamps each element's negative curvatures to zero first (downhill_stiffnesses.py).
    """
    u = drop_displacements(unknowns, model)
    elements = model.geometry.elements
    blocks = felt_element_stiffnesses(
        u[elements],
        model.geometry.shape_gradients,
        model.geometry.point_volumes,
        model.axes,
        carried_pa,
        model.law,
        fraction,
    )
    if downhill:
        blocks = downhill_stiffnesses(blocks)
    size = unknowns.shape[0]
    slots = np.asarray(model.slots)[np.asarray(elements)].reshape(-1, 81)
    rows = np.broadcast_to(slots[:, :, None], (len(slots), 81, 81)).ravel()
    cols = np.broadcast_to(slots[:, None, :], (len(slots), 81, 81)).ravel()
    values = np.asarray(blocks).ravel()
    heights = model.contact_heights_m + u[model.contact_nodes, 2]
    touching = np.asarray(heights > face_height_m)
    z_slots = np.asarray(model.slots)[np.asarray(model.contact_nodes), 2]
    contact = model.penalty_pa_per_m * np.asarray(model.contact_areas_m2) * touching
    rows = np.concatenate([rows, z_slots])
    cols = np.concatenate([cols, z_slots])
    values = np.concatenate([values, contact])
    kept = (rows < size) & (cols < size)
    return csc_array(coo_array((values[kept], (rows[kept], cols[kept])), shape=(size, size)))
