import math

import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.hammer.felt_quarter_lattice import felt_quarter_lattice
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def felt_quarter_mesh(
    head_radius_m: float,
    felt_thickness_m: float,
    leg_m: float,
    half_width_m: float,
    arc_elements: int,
    leg_elements: int,
    thickness_elements: int,
    width_elements: int,
) -> WireMesh:
    """A quarter of the hammer's felt as 27-node bricks, crown up, ready for the drop test.

    The felt wraps a half-round of radius R centred on the origin: an arc of the annulus
    R < r < R + F from the crown (θ = 0, straight up) round to the side (θ = 90°), then a
    straight leg running leg_m down the head's side. Only x ≥ 0 and y ≥ 0 are meshed: the
    planes x = 0 (through the crown, across the strings) and y = 0 (the head's middle) are
    symmetry planes. The crown's arc is graded finer near θ = 0 and the thickness finer near
    the outside, where the felt meets the face. A point at angle θ and radius r sits at
    (r·sin θ, y, r·cos θ); on the leg at depth t below the centre, at (r, y, -t).
    The mesh is returned as a WireMesh, the package's type for any 27-node brick mesh.
    """
    arc = (math.pi / 2) * (np.linspace(0, 1, 2 * arc_elements + 1)) ** 1.5
    depth = np.linspace(0, leg_m, 2 * leg_elements + 1)[1:]
    outward = 1 - (1 - np.linspace(0, 1, 2 * thickness_elements + 1)) ** 1.5
    radii = head_radius_m + felt_thickness_m * outward
    across = np.linspace(0, half_width_m, 2 * width_elements + 1)
    rows = []
    for theta in arc:
        rows.append([(r * math.sin(theta), r * math.cos(theta)) for r in radii])
    for t in depth:
        rows.append([(r, -t) for r in radii])
    section = np.array(rows)  # (along, through, xz)
    nodes, elements = felt_quarter_lattice(section, across)
    return WireMesh(nodes_m=nodes, elements=elements)
