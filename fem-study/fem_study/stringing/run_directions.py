import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def run_directions(
    mesh: WireMesh,
    displacements_m: Float[np.ndarray, "nodes 3"],
    slack_ranges_m: Float[np.ndarray, "runs 2"],
) -> Float[np.ndarray, "runs 3"]:
    """The strung wire's direction along each run, as unit vectors pointing toward the hitch pin.

    For each slack x range, the nodes on the wire's axis there (y = z = 0 in the slack wire)
    are fitted with a straight line, by the principal direction of their positions (SVD).
    """
    axis = (np.abs(mesh.nodes_m[:, 1]) < 1e-12) & (np.abs(mesh.nodes_m[:, 2]) < 1e-12)
    x = mesh.nodes_m[:, 0]
    directions = []
    for low, high in slack_ranges_m:
        chosen = axis & (x >= low) & (x <= high)
        points = mesh.nodes_m[chosen] + displacements_m[chosen]
        centred = points - points.mean(axis=0)
        direction = np.linalg.svd(centred, full_matrices=False)[2][0]
        directions.append(direction * np.sign(direction[0]))
    return np.array(directions)
