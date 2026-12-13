import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.hammer.drop_displacements import drop_displacements
from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def face_force(
    unknowns: Float[Array, " unknowns"], model: DropModel, face_height_m: float
) -> float:
    """The force between the quarter felt and the face, in newtons (times 4 for the hammer).

    F = Σ k·A·g over the surface nodes past the face by g (drop_energy.py's contact).
    """
    u = drop_displacements(unknowns, model)
    heights = model.contact_heights_m + u[model.contact_nodes, 2]
    overlap = jnp.maximum(heights - face_height_m, 0.0)
    return float(model.penalty_pa_per_m * jnp.sum(model.contact_areas_m2 * overlap))
