from dataclasses import dataclass
from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, Int, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@partial(
    jax.tree_util.register_dataclass,
    data_fields=[
        "geometry",
        "axes",
        "slots",
        "masses_kg",
        "contact_nodes",
        "contact_areas_m2",
        "contact_heights_m",
    ],
    meta_fields=["law", "penalty_pa_per_m"],
)
@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class DropModel:
    """A quarter of a hammer's felt on a rigid head, dropped onto a rigid flat face.

    The unknowns q are the free felt displacements plus, last, the head's travel w up
    towards the face. The felt's inner face is glued to the head, so its nodes move with
    w; the symmetry planes hold their normal motion. `slots` says where each node's x, y
    and z displacement comes from in q extended by one zero (index len(q) for held ones).
    Registered with JAX: arrays as data, the felt law and contact stiffness as settings.
    """

    geometry: ReferenceGeometry
    # The felt's own axes at every Gauss point (felt_point_axes.py).
    axes: Float[Array, "elements points 3 3"]
    # Where each node's displacement comes from in the extended unknowns.
    slots: Int[Array, "nodes 3"]
    # The mass behind each unknown, in kg; the head's own share sits on w.
    masses_kg: Float[Array, " unknowns"]
    # The outer-surface nodes that can touch the face, their surface shares (m²) and their
    # slack heights z (m).
    contact_nodes: Int[Array, " surface"]
    contact_areas_m2: Float[Array, " surface"]
    contact_heights_m: Float[Array, " surface"]
    law: FeltLaw
    # Contact pressure per metre of overlap with the face, in Pa/m.
    penalty_pa_per_m: float
