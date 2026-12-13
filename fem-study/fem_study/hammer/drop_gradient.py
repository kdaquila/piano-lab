from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.hammer.drop_energy import drop_energy
from fem_study.hammer.types.drop_model import DropModel


@partial(jax.jit, static_argnames=("fraction", "face_height_m"))
@jaxtyped(typechecker=beartype)
def drop_gradient(
    unknowns: Float[Array, " unknowns"],
    model: DropModel,
    carried_pa: Float[Array, "elements points 3 3"],
    fraction: float,
    face_height_m: float,
) -> Float[Array, " unknowns"]:
    """∂Π/∂q of the drop test's step potential (drop_energy.py): minus the forces, in N.

    A typed, compiled wrapper around jax.grad. The last entry is the force pushing the head
    down, against its travel w.
    """
    return jax.grad(drop_energy)(unknowns, model, carried_pa, fraction, face_height_m)
