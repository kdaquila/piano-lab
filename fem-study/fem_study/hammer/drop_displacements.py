import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def drop_displacements(
    unknowns: Float[Array, " unknowns"], model: DropModel
) -> Float[Array, "nodes 3"]:
    """Every felt node's displacement from the drop test's unknowns, in metres.

    Free components read their own unknown; nodes glued to the head read its travel w;
    components held by a symmetry plane read the extra zero.
    """
    extended = jnp.concatenate([unknowns, jnp.zeros(1, dtype=unknowns.dtype)])
    return extended[model.slots]
