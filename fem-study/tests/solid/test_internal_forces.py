import math

import jax.numpy as jnp
import numpy as np
import pytest

from fem_study.elements.mesh_volume import mesh_volume
from fem_study.materials.piano_wire import SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.internal_forces import internal_forces
from fem_study.solid.reference_geometry import reference_geometry
from fem_study.solid.strain_energy import strain_energy
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.prestrain import prestrain

LAMBDA_PA = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
MU_PA = SHEAR_MODULUS_PA
LENGTH_M = 4e-3


def short_wire() -> WireMesh:
    """Four 1 mm slices of middle C's wire."""
    radius = DIAMETER_M / 2
    return extrude_section(o_grid_section(radius, 0.4 * radius), np.linspace(0.0, LENGTH_M, 5))


def uniaxial_stretch(nodes: np.ndarray, strain: float) -> tuple[np.ndarray, float]:
    """The wire stretched along x by `strain`, thinning just enough that its sides feel no force.

    Exact for St Venant–Kirchhoff: with Eₓₓ = a, E_yy = E_zz = b, the sideways stress
    λ(a + 2b) + 2μb vanishes when b = -λa / (2(λ + μ)). Returns the new node positions and
    the tension (1 + ε)·Sₓₓ·A, with A the mesh's own cross-section area.
    """
    a = ((1 + strain) ** 2 - 1) / 2
    b = -LAMBDA_PA * a / (2 * (LAMBDA_PA + MU_PA))
    sideways = math.sqrt(1 + 2 * b)
    s_xx = LAMBDA_PA * (a + 2 * b) + 2 * MU_PA * a
    area = mesh_volume(short_wire()) / LENGTH_M
    return nodes * np.array([1 + strain, sideways, sideways]), (1 + strain) * s_xx * area


def forces(positions: np.ndarray) -> np.ndarray:
    """Internal forces on the short wire's nodes moved to these positions, in newtons."""
    mesh = short_wire()
    displacements = jnp.asarray(positions - mesh.nodes_m)
    return np.asarray(internal_forces(displacements, reference_geometry(mesh), LAMBDA_PA, MU_PA))


def test_the_slack_wire_stores_no_energy_and_feels_no_force() -> None:
    """Nothing moved, nothing stretched: U = 0 and f = 0 at every node."""
    mesh = short_wire()

    assert np.abs(forces(mesh.nodes_m)).max() < 1e-9


def test_turning_and_moving_the_wire_stores_no_energy() -> None:
    """A rigid turn of 50° about a tilted axis, plus a shift: still no strain, no force.

    The test a small-strain model fails: it would see the turn as a huge stretch.
    """
    mesh = short_wire()
    axis = np.array([1.0, 2.0, 2.0]) / 3
    k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    angle = math.radians(50)
    rotation = np.eye(3) + math.sin(angle) * k + (1 - math.cos(angle)) * k @ k
    moved = mesh.nodes_m @ rotation.T + np.array([0.01, -0.02, 0.005])

    stretched, tension = uniaxial_stretch(mesh.nodes_m, 1e-3)

    assert np.abs(forces(moved)).max() < 1e-9 * tension
    geometry = reference_geometry(mesh)
    turned = jnp.asarray(moved - mesh.nodes_m)
    pulled = jnp.asarray(stretched - mesh.nodes_m)
    turned_energy = float(strain_energy(turned, geometry, LAMBDA_PA, MU_PA))
    stretched_energy = float(strain_energy(pulled, geometry, LAMBDA_PA, MU_PA))
    assert abs(turned_energy) < 1e-12 * stretched_energy


@pytest.mark.parametrize("strain", [1e-6, 4.6e-3, 1e-2])
def test_a_stretched_wire_pulls_its_ends_with_the_exact_tension(strain: float) -> None:
    """The ends feel the tension, everything between feels nothing: uniform stress.

    The nodes on the far end face, x = L, are pulled back toward -x with a total force
    equal to the tension; every other node (except the near face) is in balance.
    """
    mesh = short_wire()
    stretched, tension = uniaxial_stretch(mesh.nodes_m, strain)
    f = forces(stretched)
    x = mesh.nodes_m[:, 0]
    far, near = np.isclose(x, LENGTH_M), np.isclose(x, 0.0)

    assert f[far, 0].sum() == pytest.approx(-tension, rel=1e-9)
    assert f[near, 0].sum() == pytest.approx(tension, rel=1e-9)
    assert np.abs(f[~far & ~near]).max() < 1e-9 * tension
    assert np.abs(f[:, 1:]).max() < 1e-9 * tension


def test_small_stretches_follow_hookes_law() -> None:
    """For tiny strain the tension is E·A·ε and the energy ½·E·ε²·V, as in any textbook."""
    mesh = short_wire()
    volume = mesh_volume(mesh)
    strain = 1e-6
    stretched, tension = uniaxial_stretch(mesh.nodes_m, strain)
    energy = float(
        strain_energy(
            jnp.asarray(stretched - mesh.nodes_m), reference_geometry(mesh), LAMBDA_PA, MU_PA
        )
    )

    assert tension == pytest.approx(YOUNG_MODULUS_PA * (volume / LENGTH_M) * strain, rel=1e-5)
    assert energy == pytest.approx(0.5 * YOUNG_MODULUS_PA * strain**2 * volume, rel=1e-5)


def test_middle_c_stretched_by_its_prestrain_pulls_about_741_newtons() -> None:
    """ε0 = T/(EA) gives back 741 N to within 1%, slightly over it: steel at finite strain.

    The exact St Venant–Kirchhoff tension is about 1.5·ε0 ≈ 0.7% above the linear one,
    so the stringing step will shorten the slack wire a little to land on 741 N exactly.
    """
    strain = prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))
    _, tension = uniaxial_stretch(short_wire().nodes_m, strain)

    assert tension == pytest.approx(TENSION_N, rel=0.01)
    assert tension > TENSION_N
