import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.stringing.strung_displacements import strung_displacements


@jaxtyped(typechecker=beartype)
def tuning_turn(
    mesh: WireMesh,
    path_points_m: Float[np.ndarray, "samples 3"],
    path_tangents: Float[np.ndarray, "samples 3"],
    path_lengths_m: Float[np.ndarray, " samples"],
    pull_m: float,
) -> Float[np.ndarray, "nodes 3"]:
    """How each node moves when the tuning pin is turned to pull its end by pull_m, in metres.

    As if the pin were turned slowly: the extra stretch is shared evenly along the wire, each
    node sliding back along the path by pull_m times its share of the slack length from the
    hitch pin (zero at the hitch pin, the whole pull at the tuning pin). Pulling only the
    end would strike the wire and send a stretching wave along it that takes hours of
    settling to damp. The slide along the path is the change in strung_displacements.py's
    placement when its strain grows by pull_m / slack length.
    """
    x = mesh.nodes_m[:, 0]
    extra = pull_m / float(x.max() - x.min())
    path = (path_points_m, path_tangents, path_lengths_m)
    before = strung_displacements(mesh, *path, 0.0, 1.0)
    after = strung_displacements(mesh, *path, extra, 1.0)
    return after - before
