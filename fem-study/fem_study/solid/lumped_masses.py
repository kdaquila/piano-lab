import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.gauss_points_3x3x3 import gauss_points_3x3x3
from fem_study.elements.hex27_shape_gradients import hex27_shape_gradients
from fem_study.elements.hex27_shape_values import hex27_shape_values
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def lumped_masses(mesh: WireMesh, density_kg_per_m3: float) -> Float[np.ndarray, " nodes"]:
    """Each node's share of the wire's mass, in kilograms.

    mₙ = Σ_elements Σ_points ρ·Nₙ·V_point: each bit of steel's mass shared out among the
    nodes by their shape functions ("row-sum lumping"). With one mass per node, a node's
    acceleration is just its force over its mass, so explicit steps never solve a matrix.
    For 27-node bricks every share is positive (the 1D shares are 1/6, 4/6, 1/6); for
    20-node bricks some would be negative, which is why we use 27.
    Source: Hughes, "The Finite Element Method" (2000), section 7.3.2.
    """
    points, weights = gauss_points_3x3x3()
    values = np.stack([hex27_shape_values(*map(float, p)) for p in points])  # (q, 27)
    gradients = np.stack([hex27_shape_gradients(*map(float, p)) for p in points])
    positions = mesh.nodes_m[mesh.elements]
    volumes = weights * np.linalg.det(np.einsum("eni,qnk->eqik", positions, gradients))
    shares = density_kg_per_m3 * np.einsum("eq,qn->en", volumes, values)
    masses = np.zeros(len(mesh.nodes_m))
    np.add.at(masses, mesh.elements, shares)
    return masses
