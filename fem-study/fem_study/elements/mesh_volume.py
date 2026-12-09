import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.elements.gauss_points_3x3x3 import gauss_points_3x3x3
from fem_study.elements.jacobian_determinants import jacobian_determinants
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def mesh_volume(mesh: WireMesh) -> float:
    """The volume the mesh fills, in cubic metres.

    V = Σ_elements Σ_points w·det J, the elements' volumes by Gauss quadrature. For the wire
    it should match π r² L closely; the small gap is the quadratic arcs standing in for
    the circle.
    """
    points, weights = gauss_points_3x3x3()
    return float(np.sum(jacobian_determinants(mesh, points) * weights))
