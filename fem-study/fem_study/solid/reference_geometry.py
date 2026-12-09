import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.elements.gauss_points_3x3x3 import gauss_points_3x3x3
from fem_study.elements.hex27_shape_gradients import hex27_shape_gradients
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def reference_geometry(mesh: WireMesh, dtype: type = np.float64) -> ReferenceGeometry:
    """Shape-function gradients and Gauss-point volumes of the slack wire, ready for JAX.

    At each Gauss point, J = Σₙ Xₙ ⊗ ∂Nₙ/∂ξ maps the element's own cube onto the slack
    wire, so ∂N/∂X = ∂N/∂ξ · J⁻¹ (chain rule), and the point stands for a volume
    w·det J. dtype picks the precision the solver will run in (np.float64 or np.float32);
    the geometry is always worked out in 64-bit first.
    Source: Bonet and Wood, "Nonlinear Continuum Mechanics for Finite Element Analysis",
    2nd ed. (2008), section 9.2.
    """
    points, weights = gauss_points_3x3x3()
    gradients_xi = np.stack([hex27_shape_gradients(*map(float, p)) for p in points])
    positions = mesh.nodes_m[mesh.elements]  # (elements, 27, 3)
    jacobians = np.einsum("eni,qnk->eqik", positions, gradients_xi)
    inverses = np.linalg.inv(jacobians)
    gradients_x = np.einsum("qnk,eqki->eqni", gradients_xi, inverses)
    volumes = weights * np.linalg.det(jacobians)
    return ReferenceGeometry(
        elements=jnp.asarray(mesh.elements),
        shape_gradients=jnp.asarray(gradients_x, dtype=dtype),
        point_volumes=jnp.asarray(volumes, dtype=dtype),
    )
