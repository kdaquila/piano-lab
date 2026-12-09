import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def strung_displacements(
    mesh: WireMesh,
    path_points_m: Float[np.ndarray, "samples 3"],
    path_tangents: Float[np.ndarray, "samples 3"],
    path_lengths_m: Float[np.ndarray, " samples"],
    strain: float,
    thinning: float,
) -> Float[np.ndarray, "nodes 3"]:
    """Displacements that lay the slack wire along a path, stretched by `strain`, in metres.

    The starting guess for stringing. Measured back from the hitch pin end, a point a slack
    distance X from that end lands at a distance (1 + strain)·X back along the path, so the
    hitch pin end sits at the path's end and the tuning pin end wherever the stretched wire
    reaches: the tuning pin is "turned" by choosing the strain. Each cross-section is turned
    to face along the path (the smallest rotation taking x onto the tangent, by Rodrigues'
    formula) and shrunk by `thinning` (the wire thins as it stretches).
    """
    x = mesh.nodes_m[:, 0]
    along = path_lengths_m[-1] - (1 + strain) * (x.max() - x)
    centre = np.stack([np.interp(along, path_lengths_m, path_points_m[:, k]) for k in range(3)], 1)
    tangent = np.stack([np.interp(along, path_lengths_m, path_tangents[:, k]) for k in range(3)], 1)
    tangent /= np.linalg.norm(tangent, axis=1, keepdims=True)

    axis = np.cross(np.array([1.0, 0.0, 0.0]), tangent)
    sin = np.linalg.norm(axis, axis=1, keepdims=True)
    cos = tangent[:, :1]
    unit = axis / np.maximum(sin, 1e-300)
    offset = thinning * mesh.nodes_m * np.array([0.0, 1.0, 1.0])
    turned = (
        offset * cos
        + np.cross(unit, offset) * sin
        + unit * np.sum(unit * offset, axis=1, keepdims=True) * (1 - cos)
    )
    return centre + turned - mesh.nodes_m
