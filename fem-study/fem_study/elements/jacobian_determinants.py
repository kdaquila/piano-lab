import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.hex27_shape_gradients import hex27_shape_gradients
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def jacobian_determinants(
    mesh: WireMesh, points: Float[np.ndarray, "points 3"]
) -> Float[np.ndarray, "elements points"]:
    """The Jacobian determinant det J of every element at the given points (ξ, η, ζ).

    J = ∂x/∂ξ = Σₙ xₙ ⊗ ∂Nₙ/∂ξ. det J is how much the element's own unit cube is
    scaled in volume at that point, in m³ per unit of (ξ, η, ζ) volume: positive in a
    healthy element, zero or negative where it's folded inside out.
    """
    gradients = np.stack([hex27_shape_gradients(*map(float, p)) for p in points])
    positions = mesh.nodes_m[mesh.elements]  # (elements, 27, 3)
    jacobians = np.einsum("eni,qnk->eqik", positions, gradients)
    return np.linalg.det(jacobians)
