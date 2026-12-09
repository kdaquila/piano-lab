from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.internal_forces import internal_forces
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def solid_forces(
    displacements_m: Float[Array, "nodes 3"], model: SolidModel
) -> Float[Array, "nodes 3"]:
    """The steel's force on each node, in newtons, worked out in the geometry's precision.

    Mixed precision: the state (displacements, velocities) is kept in 64-bit, so the tiny
    motion of each step (about 1e-8 m) isn't rounded away, while the expensive force
    arithmetic runs in whatever precision the geometry was built in (64- or 32-bit,
    solid/reference_geometry.py). The displacements are rounded down on the way in and the
    forces returned in the state's precision.
    """
    precision = model.geometry.shape_gradients.dtype
    forces = internal_forces(
        displacements_m.astype(precision),
        model.geometry,
        model.lame_lambda_pa,
        model.shear_modulus_pa,
    )
    return forces.astype(displacements_m.dtype)
