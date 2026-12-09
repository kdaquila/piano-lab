from pathlib import Path

import meshio
import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped
from numpy.typing import ArrayLike

from fem_study.io.vtk_hex27_order import VTK_HEX27_ORDER
from fem_study.mesh.types.wire_mesh import WireMesh


@jaxtyped(typechecker=beartype)
def write_vtu(
    path: Path, mesh: WireMesh, element_fields: dict[str, Float[np.ndarray, " elements"]]
) -> None:
    """Save the mesh, with one value per element for each field, as a .vtu file for ParaView.

    A typed wrapper around meshio, which writes VTK's XML format. meshio passes node order
    through unchanged, so each element's nodes are first put into VTK's order
    (io/vtk_hex27_order.py). Creates the folder if needed.
    """
    path.parent.mkdir(parents=True, exist_ok=True)
    cells: list[meshio.CellBlock | tuple[str, ArrayLike]] = [
        meshio.CellBlock("hexahedron27", mesh.elements[:, list(VTK_HEX27_ORDER)])
    ]
    cell_data: dict[str, list[ArrayLike]] = {
        name: [values] for name, values in element_fields.items()
    }
    meshio.Mesh(mesh.nodes_m, cells, cell_data=cell_data).write(path)
