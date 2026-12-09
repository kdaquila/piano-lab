from pathlib import Path

import meshio
import numpy as np

from fem_study.io.vtk_hex27_order import VTK_HEX27_ORDER
from fem_study.io.write_vtu import write_vtu
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.o_grid_section import o_grid_section

# VTK's own node positions for its 27-node brick, in (ξ, η, ζ), as VTK 9.7.2 printed them
# from vtkTriQuadraticHexahedron.GetParametricCoords(): the source of truth for the order.
VTK_PARAMETRIC: list[tuple[int, int, int]] = [
    (-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1),
    (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1),
    (0, -1, -1), (1, 0, -1), (0, 1, -1), (-1, 0, -1),
    (0, -1, 1), (1, 0, 1), (0, 1, 1), (-1, 0, 1),
    (-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0),
    (-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0), (0, 0, -1), (0, 0, 1), (0, 0, 0),
]  # fmt: skip


def test_the_order_matches_vtks_own_node_positions() -> None:
    """VTK node i is our lattice node a + 3b + 9c at (a - 1, b - 1, c - 1) = VTK's position."""
    ours = [(xi + 1) + 3 * (eta + 1) + 9 * (zeta + 1) for xi, eta, zeta in VTK_PARAMETRIC]

    assert list(VTK_HEX27_ORDER) == ours


def test_a_written_mesh_reads_back_the_same(tmp_path: Path) -> None:
    """Points, VTK-ordered elements and fields survive the round trip through the file."""
    mesh = extrude_section(o_grid_section(5e-4, 2e-4), np.array([0.0, 1e-3]))
    field = np.arange(12, dtype=np.float64)

    write_vtu(tmp_path / "wire.vtu", mesh, {"field": field})
    back = meshio.read(tmp_path / "wire.vtu")

    assert np.allclose(back.points, mesh.nodes_m)
    assert np.array_equal(back.cells_dict["hexahedron27"], mesh.elements[:, list(VTK_HEX27_ORDER)])
    assert np.array_equal(back.cell_data["field"][0], field)
