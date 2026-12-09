import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.strain_energy import strain_energy
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def internal_forces(
    displacements_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    lame_lambda_pa: float,
    shear_modulus_pa: float,
) -> Float[Array, "nodes 3"]:
    """The force the stretched steel puts on each node, in newtons.

    f = -∂U/∂u: each node is pushed downhill in the stored energy U (solid/strain_energy.py).
    A typed wrapper around jax.grad, which differentiates U exactly, so no force or
    stiffness formula is ever derived by hand.
    """
    gradient = jax.grad(strain_energy)(displacements_m, geometry, lame_lambda_pa, shear_modulus_pa)
    return -gradient
