import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.types.section_mesh import SectionMesh
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def extrude_section(
    section: SectionMesh, boundaries_m: Float[np.ndarray, " boundaries"]
) -> WireMesh:
    """The wire: the cross-section repeated along x, one slice of elements per interval.

    Quadratic elements need a layer of nodes halfway along each element too, so the node
    layers sit at every boundary and every midpoint: 2·(elements along) + 1 layers. Node
    p of layer l is numbered l·P + p (P points per slice), and element node (a, b, c) of
    slice e takes the section cell's point a + 3b from layer 2e + c.
    """
    midpoints = 0.5 * (boundaries_m[:-1] + boundaries_m[1:])
    layers = np.empty(2 * len(boundaries_m) - 1)
    layers[0::2] = boundaries_m
    layers[1::2] = midpoints
    points = len(section.points_m)

    nodes = np.empty((len(layers) * points, 3))
    for layer, x in enumerate(layers):
        rows = slice(layer * points, (layer + 1) * points)
        nodes[rows, 0] = x
        nodes[rows, 1:] = section.points_m

    elements: list[list[int]] = []
    for e in range(len(boundaries_m) - 1):
        for cell in section.cells:
            elements.append([(2 * e + c) * points + int(p) for c in range(3) for p in cell])

    return WireMesh(nodes_m=nodes, elements=np.array(elements, dtype=np.int64))
