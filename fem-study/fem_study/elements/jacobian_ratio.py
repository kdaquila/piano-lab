import itertools

import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.jacobian_determinants import jacobian_determinants
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def jacobian_ratio(mesh: WireMesh) -> Float[np.ndarray, " elements"]:
    """Each element's shape quality: smallest det J over largest, at its 27 nodes (no unit).

    1 for an element that's a box, or any shape whose volume is spread evenly through it;
    lower as it tapers or is squeezed toward one side; 0 or below where it folds inside out,
    which the solver can't use. The O-grid's ring elements score about 0.25 by design:
    they're wedges, about twice as wide at the circle as at the inner square. It says
    nothing about length against width; that's the element length field.
    """
    lattice = np.array(list(itertools.product((-1.0, 0.0, 1.0), repeat=3)))
    determinants = jacobian_determinants(mesh, lattice)
    return determinants.min(axis=1) / determinants.max(axis=1)
