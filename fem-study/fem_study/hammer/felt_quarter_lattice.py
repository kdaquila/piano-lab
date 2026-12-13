import numpy as np
from beartype import beartype
from jaxtyping import Float, Int, jaxtyped


@jaxtyped(typechecker=beartype)
def felt_quarter_lattice(
    section_m: Float[np.ndarray, "along through 2"], across_m: Float[np.ndarray, " across"]
) -> tuple[Float[np.ndarray, "nodes 3"], Int[np.ndarray, "elements 27"]]:
    """Nodes and 27-node bricks from a grid of section points (x, z) repeated across y.

    Node (i, j, k), i along the felt, j through its thickness, k across, gets index
    i + I·(j + J·k). Each brick lists its nodes in lattice order a + 3b + 9c with a through
    the thickness, b along the felt and c across, which keeps every brick's Jacobian
    positive (outward × along points across the strings, +y).
    """
    along, through = section_m.shape[0], section_m.shape[1]
    across = len(across_m)
    j, i, k = np.meshgrid(np.arange(through), np.arange(along), np.arange(across))
    nodes = np.stack(
        [section_m[i, j, 0], across_m[k], section_m[i, j, 1]], axis=-1
    )  # (along, through, across, 3)
    index = i + along * (j + through * k)
    flat_nodes = np.zeros((along * through * across, 3))
    flat_nodes[index.ravel()] = nodes.reshape(-1, 3)
    elements = []
    for ke in range(0, across - 1, 2):
        for je in range(0, through - 1, 2):
            for ie in range(0, along - 1, 2):
                local = [
                    (ie + b) + along * ((je + a) + through * (ke + c))
                    for c in range(3)
                    for b in range(3)
                    for a in range(3)
                ]
                elements.append(local)
    return flat_nodes, np.array(elements, dtype=np.int64)
