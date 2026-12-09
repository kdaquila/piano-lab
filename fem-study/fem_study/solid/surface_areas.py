import itertools
import math

import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.elements.quadratic_lagrange import quadratic_lagrange
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def surface_areas(mesh: WireMesh) -> Float[np.ndarray, " nodes"]:
    """Each node's share of the wire's outer surface, in m²; zero for nodes inside.

    The outer faces are the elements' a = 2 faces whose nine nodes all lie on the wire's
    surface (the O-grid ring's outer side). Over each, A_n = Σ_points N_n·|∂x/∂η × ∂x/∂ζ|·w,
    the face's area shared out by its 9-node shape functions, as the masses are. Contact
    turns a pressure into a force on a node through this share.
    """
    radius = np.hypot(mesh.nodes_m[:, 1], mesh.nodes_m[:, 2])
    outer = np.array([2 + 3 * b + 9 * c for c in range(3) for b in range(3)])
    g = math.sqrt(3 / 5)
    line = [(-g, 5 / 9), (0.0, 8 / 9), (g, 5 / 9)]
    areas = np.zeros(len(mesh.nodes_m))
    for nodes in mesh.elements[:, outer]:
        if not np.allclose(radius[nodes], radius.max(), rtol=1e-9):
            continue
        face = mesh.nodes_m[nodes].reshape(3, 3, 3)  # (c, b, xyz)
        for (eta, w_eta), (zeta, w_zeta) in itertools.product(line, line):
            ne, nz = quadratic_lagrange(eta), quadratic_lagrange(zeta)
            d_eta = np.einsum("b,c,cbi->i", ne[1], nz[0], face)
            d_zeta = np.einsum("b,c,cbi->i", ne[0], nz[1], face)
            weight = np.linalg.norm(np.cross(d_eta, d_zeta)) * w_eta * w_zeta
            np.add.at(areas, nodes, weight * np.einsum("c,b->cb", nz[0], ne[0]).ravel())
    return areas
