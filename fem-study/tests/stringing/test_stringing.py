import math

import jax.numpy as jnp
import numpy as np

from fem_study.elements.element_lengths import element_lengths
from fem_study.elements.mesh_volume import mesh_volume
from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.solid.reference_geometry import reference_geometry
from fem_study.solid.section_forces import section_forces
from fem_study.solid.surface_areas import surface_areas
from fem_study.stepping.highest_frequency import highest_frequency
from fem_study.stepping.stable_time_step import stable_time_step
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.contact_forces import contact_forces
from fem_study.stringing.middle_c_path_vertices import middle_c_path_vertices
from fem_study.stringing.middle_c_supports import middle_c_supports
from fem_study.stringing.rounded_path import rounded_path
from fem_study.stringing.settle import settle
from fem_study.stringing.strung_displacements import strung_displacements
from fem_study.stringing.support_gaps import support_gaps
from fem_study.stringing.support_reactions import support_reactions
from fem_study.stringing.types.contact_model import ContactModel
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.prestrain import prestrain
from fem_study.theory.uniaxial_stretch import uniaxial_stretch

LAMBDA_PA = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
RADIUS_M = DIAMETER_M / 2


def short_wire() -> WireMesh:
    """Eight 1 mm slices of middle C's wire."""
    section = o_grid_section(RADIUS_M, 0.4 * RADIUS_M)
    return extrude_section(section, np.linspace(0.0, 8e-3, 9))


def test_the_exact_stretch_matches_the_solid_at_the_simple_prestrain() -> None:
    """745.6 N, what the meshed wire carries at ε0 = T/(EA) (tests/solid), needs ε0 back.

    On the mesh's own cross-section (0.078% short of πr²), to the 0.05 N rounding.
    """
    eps0 = prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))
    area = mesh_volume(short_wire()) / 8e-3
    strain, thinning = uniaxial_stretch(745.6, area, LAMBDA_PA, SHEAR_MODULUS_PA)

    assert abs(strain - eps0) < 5e-7
    assert 0.99 < thinning < 1


def test_the_surface_shares_add_up_to_the_wire_surface() -> None:
    """Σ A_n = 2πr·length, within the 45° quadratic arcs' small shortfall."""
    mesh = short_wire()
    areas = surface_areas(mesh)

    assert abs(areas.sum() / (2 * math.pi * RADIUS_M * 8e-3) - 1) < 1e-3
    assert (areas >= 0).all()


def test_a_stretched_wire_carries_its_tension_through_every_section() -> None:
    """Stretched to 741 N with free sides, every slice's section force is (741 N, 0, 0)."""
    mesh = short_wire()
    area = mesh_volume(mesh) / 8e-3
    strain, thinning = uniaxial_stretch(TENSION_N, area, LAMBDA_PA, SHEAR_MODULUS_PA)
    moved = mesh.nodes_m * np.array([1 + strain, thinning, thinning])
    forces = section_forces(
        jnp.asarray(moved - mesh.nodes_m),
        reference_geometry(mesh),
        LAMBDA_PA,
        SHEAR_MODULUS_PA,
        jnp.asarray(element_lengths(mesh)),
        12,
    )

    assert np.allclose(np.asarray(forces), [TENSION_N, 0, 0], atol=1e-6 * TENSION_N)


def test_the_rounded_path_is_smooth_and_touches_every_corner() -> None:
    """The rounded path is smooth and touches each corner, where the support is.

    About as long as the corners' polyline (moving the corners out adds 13 µm), no kinks,
    and each arc's middle passes within 1 µm of its corner.
    """
    vertices = middle_c_path_vertices()
    points, tangents, lengths = rounded_path(vertices, 7e-3, 1e-4)
    polyline = np.linalg.norm(np.diff(vertices, axis=0), axis=1).sum()

    assert abs(lengths[-1] - polyline) < 2e-5
    assert np.linalg.norm(np.diff(tangents, axis=0), axis=1).max() < 3e-3
    for corner in vertices[1:-1]:
        assert np.linalg.norm(points - corner, axis=1).min() < 1e-6


def test_laying_a_wire_along_a_straight_path_stretches_it_evenly() -> None:
    """Along a straight path ending at the wire's own end, x → x_end - (1 + ε)(x_end - x)."""
    mesh = short_wire()
    end = mesh.nodes_m[:, 0].max()
    path = np.array([[end - 1.0, 0, 0], [end, 0, 0]])
    points, tangents, lengths = rounded_path(path, 7e-3, 1e-4)
    u = strung_displacements(mesh, points, tangents, lengths, 0.01, 0.99)

    expected = mesh.nodes_m * np.array([0, 0.99, 0.99])
    expected[:, 0] = end - 1.01 * (end - mesh.nodes_m[:, 0])
    assert np.allclose(mesh.nodes_m + u, expected, atol=1e-9)


def test_support_gaps_are_zero_on_each_surface_and_negative_inside() -> None:
    """Points placed on each support's surface, then pushed 1 µm into it."""
    s = middle_c_supports()
    on = np.array(
        [
            [0.0, 0.0, s.agraffe_axis_z_m - s.agraffe_hole_radius_m],
            [0.66, 0.0, s.bridge_line_z_m + s.bridge_edge_radius_m],
            [s.front_pin_x_m, s.front_pin_y_m + s.pin_radius_m, 0.0],
            [s.back_pin_x_m, s.back_pin_y_m - s.pin_radius_m, 0.0],
        ]
    )
    into = on + 1e-6 * np.array([[0, 0, -1], [0, 0, -1], [0, -1, 0], [0, 1, 0]])

    assert np.allclose(np.diag(np.asarray(support_gaps(jnp.asarray(on), s))), 0, atol=1e-12)
    assert np.allclose(np.diag(np.asarray(support_gaps(jnp.asarray(into), s))), -1e-6, atol=1e-12)


def test_contact_pushes_straight_out_with_the_penalty_force() -> None:
    """A node 1 µm into the front pin gets f = k·A·d, pointing out of the pin.

    The pin feels the same force reversed, and the other supports nothing.
    """
    s = middle_c_supports()
    on = np.array([[s.front_pin_x_m, s.front_pin_y_m + s.pin_radius_m, 0.0]])
    contact = ContactModel(
        nodes=jnp.array([0]),
        slack_positions_m=jnp.asarray(on),
        areas_m2=jnp.array([1e-8]),
        supports=s,
        stiffness_pa_per_m=4e14,
    )
    u = jnp.array([[0.0, -1e-6, 0.0]])
    push = np.asarray(contact_forces(u, contact))
    reactions = np.asarray(support_reactions(u, contact))

    assert np.allclose(push, [[0, 4e14 * 1e-8 * 1e-6, 0]], rtol=1e-6)
    assert np.allclose(reactions[2], -push[0], rtol=1e-6)
    assert np.allclose(np.delete(reactions, 2, axis=0), 0)


def test_relaxation_brings_a_disturbed_wire_back_to_rest() -> None:
    """A short stretched wire, held at both ends, its inside nodes jostled by up to 1 µm.

    Settling with the drag critically damping its slowest mode, the sideways fundamental
    ω = π·√(T/(ρA))/L, must return it to the even stretch, with every force near zero.
    """
    mesh = short_wire()
    area = mesh_volume(mesh) / 8e-3
    strain, thinning = uniaxial_stretch(TENSION_N, area, LAMBDA_PA, SHEAR_MODULUS_PA)
    even = mesh.nodes_m * np.array([strain, thinning - 1, thinning - 1])
    x = mesh.nodes_m[:, 0]
    held = np.isclose(x, x.min()) | np.isclose(x, x.max())
    jostle = np.random.default_rng(0).uniform(-1e-6, 1e-6, mesh.nodes_m.shape)
    model = SolidModel(
        geometry=reference_geometry(mesh),
        masses_kg=jnp.asarray(lumped_masses(mesh, DENSITY_KG_PER_M3)),
        free=jnp.asarray((~held).astype(np.float64)[:, None]),
        lame_lambda_pa=LAMBDA_PA,
        shear_modulus_pa=SHEAR_MODULUS_PA,
    )
    far = ContactModel(
        nodes=jnp.array([0]),
        slack_positions_m=jnp.zeros((1, 3)),
        areas_m2=jnp.array([0.0]),
        supports=middle_c_supports(),
        stiffness_pa_per_m=0.0,
    )
    start = jnp.asarray(even + jostle * (~held)[:, None])
    time_step = stable_time_step(highest_frequency(start, model), safety=0.7)
    slowest = math.pi * math.sqrt(TENSION_N / (DENSITY_KG_PER_M3 * area)) / 8e-3
    state = (start, jnp.zeros_like(start))
    state, _, worst = settle(state, model, far, time_step, 2 * slowest, 1e-6, 40000)

    assert worst < 1e-6
    assert np.abs(np.asarray(state[0]) - even).max() < 1e-9
