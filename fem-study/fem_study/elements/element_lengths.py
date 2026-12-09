import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def element_lengths(mesh: WireMesh) -> Float[np.ndarray, " elements"]:
    """How long each element is along the wire, in metres.

    The distance in x from the element's first node layer (c = 0) to its last (c = 2),
    taken at its node 0: the wire is straight along x, so every node of a layer has the
    same x.
    """
    x = mesh.nodes_m[:, 0]
    return x[mesh.elements[:, 18]] - x[mesh.elements[:, 0]]
