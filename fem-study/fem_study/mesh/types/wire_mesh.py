from dataclasses import dataclass

import numpy as np
from beartype import beartype
from jaxtyping import Float, Int, jaxtyped


@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class WireMesh:
    """The whole wire as 27-node quadratic bricks, slack and straight along x.

    Each element lists its 27 nodes in lattice order, a + 3b + 9c: a and b (0, 1, 2) step
    across the cross-section as in SectionMesh, c along the wire toward +x. In the element's
    own coordinates (ξ, η, ζ), each running from -1 to 1, node (a, b, c) sits at
    (a - 1, b - 1, c - 1).
    """

    # Node positions (x, y, z), in metres: along the wire, sideways, up.
    nodes_m: Float[np.ndarray, "nodes 3"]
    # For each element, the indices of its 27 nodes.
    elements: Int[np.ndarray, "elements 27"]
