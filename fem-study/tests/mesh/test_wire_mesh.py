import numpy as np
import pytest

from fem_study.elements.element_lengths import element_lengths
from fem_study.elements.jacobian_determinants import jacobian_determinants
from fem_study.elements.jacobian_ratio import jacobian_ratio
from fem_study.elements.mesh_volume import mesh_volume
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.graded_boundaries import graded_boundaries
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.settings import COARSE_ELEMENT_LENGTH_M, FINE_ELEMENT_LENGTH_M, GROWTH_RATIO
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.strings.middle_c import DIAMETER_M

RADIUS_M = DIAMETER_M / 2


def short_wire() -> WireMesh:
    """Three slices of middle C's cross-section, 1 mm each: quick to check."""
    return extrude_section(
        o_grid_section(RADIUS_M, 0.4 * RADIUS_M), np.array([0.0, 1e-3, 2e-3, 3e-3])
    )


def test_the_section_has_57_points_and_12_cells_each_used() -> None:
    """25 in the square, 16 halfway out, 16 on the circle; every point belongs to a cell."""
    section = o_grid_section(RADIUS_M, 0.4 * RADIUS_M)

    assert section.points_m.shape == (57, 2)
    assert section.cells.shape == (12, 9)
    assert set(section.cells.ravel()) == set(range(57))


def test_the_outer_points_lie_on_the_circle() -> None:
    """The last 16 points are the wire's surface, at its exact radius."""
    section = o_grid_section(RADIUS_M, 0.4 * RADIUS_M)

    radii = np.hypot(section.points_m[41:, 0], section.points_m[41:, 1])

    assert radii == pytest.approx(RADIUS_M, rel=1e-12)


def test_no_element_is_inside_out() -> None:
    """The Jacobian det J > 0 at all 27 nodes of every element of the real mesh."""
    mesh = middle_c_wire_mesh()

    assert jacobian_ratio(mesh).min() > 0.2
    lattice = np.array(
        [[a, b, c] for c in (-1.0, 0.0, 1.0) for b in (-1.0, 0.0, 1.0) for a in (-1.0, 0.0, 1.0)]
    )
    assert jacobian_determinants(mesh, lattice).min() > 0


def test_the_volume_is_a_cylinders_to_a_tenth_of_a_percent() -> None:
    """V ≈ π r² L; quadratic arcs over 45° fall short of the circle by about 0.08%."""
    mesh = short_wire()

    cylinder_m3 = np.pi * RADIUS_M**2 * 3e-3

    assert mesh_volume(mesh) == pytest.approx(cylinder_m3, rel=1e-3)


def test_neighbours_shared_nodes_are_the_same_nodes() -> None:
    """Each element's last node layer is its neighbour's first: no gaps between slices."""
    mesh = short_wire()

    first, second = mesh.elements[:12], mesh.elements[12:24]

    assert np.array_equal(first[:, 18:27], second[:, 0:9])


def test_the_grading_keeps_to_its_limits() -> None:
    """Fine in the zones, never above coarse, neighbours within the 15% growth ratio."""
    boundaries = graded_boundaries(
        -0.05, 0.1, ((-0.002, 0.002),), FINE_ELEMENT_LENGTH_M, COARSE_ELEMENT_LENGTH_M, GROWTH_RATIO
    )
    lengths = np.diff(boundaries)

    assert boundaries[0] == pytest.approx(-0.05)
    assert boundaries[-1] == pytest.approx(0.1)
    assert lengths.min() == pytest.approx(FINE_ELEMENT_LENGTH_M, rel=0.01)
    assert lengths.max() <= COARSE_ELEMENT_LENGTH_M * 1.01
    assert np.max(lengths[1:] / lengths[:-1]) < GROWTH_RATIO * 1.01
    assert np.max(lengths[:-1] / lengths[1:]) < GROWTH_RATIO * 1.01


def test_middle_c_is_fine_at_the_agraffe_and_the_bridge() -> None:
    """The shortest elements sit at the bearing points, x = 0 and the bridge, slack."""
    mesh = middle_c_wire_mesh()
    lengths = element_lengths(mesh)
    x = mesh.nodes_m[mesh.elements[:, 0], 0]

    fine = lengths < 1.01 * FINE_ELEMENT_LENGTH_M

    assert fine[np.abs(x) < 1e-3].all()
    assert fine[np.abs(x - 0.654) < 1e-3].all()
    assert not fine[np.abs(x - 0.3) < 1e-2].any()
