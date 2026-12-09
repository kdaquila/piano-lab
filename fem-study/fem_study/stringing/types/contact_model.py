from dataclasses import dataclass
from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, Int, jaxtyped

from fem_study.stringing.types.supports import Supports


@partial(
    jax.tree_util.register_dataclass,
    data_fields=["nodes", "slack_positions_m", "areas_m2"],
    meta_fields=["supports", "stiffness_pa_per_m"],
)
@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class ContactModel:
    """What contact needs: the wire's surface nodes, where the supports are, how stiff contact is.

    Only surface nodes can touch a support. Their strung position is their slack position
    plus their displacement, so the slack positions are kept here. Registered with JAX like
    SolidModel: the arrays are data, the supports and stiffness fixed settings.
    """

    # Indices of the nodes on the wire's surface.
    nodes: Int[Array, " surface"]
    # Their positions in the slack wire, in metres (64-bit).
    slack_positions_m: Float[Array, "surface 3"]
    # Each one's share of the surface, in m² (solid/surface_areas.py).
    areas_m2: Float[Array, " surface"]
    supports: Supports
    # Contact pressure per metre of overlap, in Pa/m (contact_energy.py).
    stiffness_pa_per_m: float
