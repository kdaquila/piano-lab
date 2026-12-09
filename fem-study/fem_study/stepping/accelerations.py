from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.internal_forces import internal_forces
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def accelerations(
    positions_m: Float[Array, "nodes 3"], model: SolidModel
) -> Float[Array, "nodes 3"]:
    """Each node's acceleration from the steel's forces, in m/s²; zero at the held ends.

    aₙ = fₙ / mₙ (Newton's second law, one mass per node), times 0 where a node is held.
    """
    forces = internal_forces(
        positions_m, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa
    )
    return model.free * forces / model.masses_kg[:, None]
