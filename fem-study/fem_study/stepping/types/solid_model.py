from dataclasses import dataclass
from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.types.reference_geometry import ReferenceGeometry


@partial(
    jax.tree_util.register_dataclass,
    data_fields=["geometry", "masses_kg", "free"],
    meta_fields=["lame_lambda_pa", "shear_modulus_pa"],
)
@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class SolidModel:
    """Everything a time step needs about the wire: its geometry, masses, steel and ends.

    Registered with JAX: the arrays are passed into compiled functions as data, the two
    material constants as fixed settings (changing them recompiles).
    """

    geometry: ReferenceGeometry
    # Each node's mass, in kilograms (solid/lumped_masses.py).
    masses_kg: Float[Array, " nodes"]
    # 1 for a node free to move, 0 for one held in place (the wire's two ends), per node.
    free: Float[Array, "nodes 1"]
    # Lamé's λ and the shear modulus μ of the steel, in pascals.
    lame_lambda_pa: float
    shear_modulus_pa: float
