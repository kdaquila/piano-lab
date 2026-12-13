import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.gauss_points_3x3x3 import gauss_points_3x3x3
from fem_study.elements.hex27_shape_values import hex27_shape_values
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def felt_point_axes(mesh: WireMesh) -> Float[np.ndarray, "elements points 3 3"]:
    """The felt's own axes at every Gauss point of the hammer felt: along, through, across.

    Each matrix's columns are unit vectors: along the felt strip, through its thickness
    (outward from the head) and across the strings (+y). Round the half-round (z > 0) the
    thickness runs radially from the centre; down the legs (z ≤ 0) it runs along +x.
    The felt is pressed and glued in layers this way, so these are its natural axes.
    """
    points, _ = gauss_points_3x3x3()
    values = np.stack([hex27_shape_values(*map(float, p)) for p in points])  # (q, 27)
    positions = np.einsum("qn,eni->eqi", values, mesh.nodes_m[mesh.elements])
    x, z = positions[..., 0], positions[..., 2]
    radius = np.hypot(x, z)
    on_arc = z > 0
    through = np.zeros(positions.shape)
    through[..., 0] = np.where(on_arc, x / radius, 1.0)
    through[..., 2] = np.where(on_arc, z / radius, 0.0)
    across = np.zeros(positions.shape)
    across[..., 1] = 1.0
    along = np.cross(across, through)
    return np.stack([along, through, across], axis=-1)
