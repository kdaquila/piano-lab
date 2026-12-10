import math

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.elements.mesh_volume import mesh_volume
from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.solid.reference_geometry import reference_geometry
from fem_study.solid.strain_energy import strain_energy
from fem_study.solid.surface_areas import surface_areas
from fem_study.statics.banded_stiffness import banded_stiffness
from fem_study.statics.newton_solve import newton_solve
from fem_study.stepping.highest_frequency import highest_frequency
from fem_study.stepping.stable_time_step import stable_time_step
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.contact_energy import contact_energy
from fem_study.stringing.middle_c_supports import middle_c_supports
from fem_study.stringing.out_of_balance import out_of_balance
from fem_study.stringing.settle import settle
from fem_study.stringing.types.contact_model import ContactModel
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.uniaxial_stretch import uniaxial_stretch

LAMBDA_PA = lame_lambda(2.02e11, SHEAR_MODULUS_PA)
RADIUS_M = DIAMETER_M / 2
LENGTH_M = 8e-3


def short_wire() -> WireMesh:
    """Eight 1 mm slices of middle C's wire."""
    section = o_grid_section(RADIUS_M, 0.4 * RADIUS_M)
    return extrude_section(section, np.linspace(0.0, LENGTH_M, 9))


def stretched_on_a_pin(press_m: float) -> tuple[jnp.ndarray, SolidModel, ContactModel]:
    """The short wire stretched to 741 N, both end faces held, beside middle C's front pin.

    Contact sees the wire moved so its middle's surface would sink press_m into the pin's
    side (the steel's energy doesn't care where the wire is, so only contact sees the move).
    """
    mesh = short_wire()
    area = mesh_volume(mesh) / LENGTH_M
    strain, thinning = uniaxial_stretch(TENSION_N, area, LAMBDA_PA, SHEAR_MODULUS_PA)
    even = mesh.nodes_m * np.array([strain, thinning - 1, thinning - 1])
    x = mesh.nodes_m[:, 0]
    held = np.isclose(x, x.min()) | np.isclose(x, x.max())
    model = SolidModel(
        geometry=reference_geometry(mesh),
        masses_kg=jnp.asarray(lumped_masses(mesh, DENSITY_KG_PER_M3)),
        free=jnp.asarray((~held).astype(np.float64)[:, None]),
        lame_lambda_pa=LAMBDA_PA,
        shear_modulus_pa=SHEAR_MODULUS_PA,
    )
    s = middle_c_supports()
    areas = surface_areas(mesh)
    surface = np.flatnonzero(areas)
    middle = (1 + strain) * LENGTH_M / 2
    shift = np.array(
        [
            s.front_pin_x_m - middle,
            s.front_pin_y_m + s.pin_radius_m + RADIUS_M * thinning - press_m,
            0,
        ]
    )
    contact = ContactModel(
        nodes=jnp.asarray(surface),
        slack_positions_m=jnp.asarray(mesh.nodes_m[surface] + shift),
        areas_m2=jnp.asarray(areas[surface]),
        supports=s,
        stiffness_pa_per_m=2.02e11 / RADIUS_M,
    )
    return jnp.asarray(even), model, contact


def total_energy(u: jnp.ndarray, model: SolidModel, contact: ContactModel) -> jnp.ndarray:
    """The steel's energy plus contact's, in joules."""
    steel = strain_energy(u, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa)
    return steel + jnp.sum(contact_energy(u, contact))


def test_the_banded_stiffness_is_the_energys_exact_curvature() -> None:
    """The assembled band equals JAX's full Hessian of the total energy on the free unknowns.

    With the wire pressed 2 µm into a pin, so contact's blocks are in it too.
    """
    u, model, contact = stretched_on_a_pin(2e-6)
    band = banded_stiffness(u, model, contact)
    half, n = band.shape[0] - 1, band.shape[1]
    dense = np.zeros((n, n))
    for offset in range(half + 1):
        diagonal = band[half - offset, offset:]
        dense[np.arange(n - offset), np.arange(offset, n)] = diagonal
        dense[np.arange(offset, n), np.arange(n - offset)] = diagonal
    exact = jax.hessian(lambda flat: total_energy(flat.reshape(-1, 3), model, contact))(u.ravel())
    free = np.repeat(np.asarray(model.free)[:, 0] > 0.5, 3)
    exact = np.asarray(exact)[np.ix_(free, free)]

    assert np.abs(np.asarray(contact_energy(u, contact))).sum() > 0
    assert np.allclose(dense[np.ix_(free, free)], exact, rtol=1e-9, atol=1e-6 * np.abs(exact).max())
    assert np.allclose(np.diag(dense)[~free], 1.0)


def test_newton_brings_a_jostled_wire_back_in_a_few_updates() -> None:
    """Inside nodes jostled by up to 1 µm; Newton finds the even stretch to 1e-9 N."""
    u, model, contact = stretched_on_a_pin(-1e-3)  # the pin far away
    jostle = np.random.default_rng(0).uniform(-1e-6, 1e-6, u.shape) * np.asarray(model.free)
    solved, updates, worst = newton_solve(
        u + jostle,
        lambda v: total_energy(v, model, contact),
        lambda v: out_of_balance(v, model, contact),
        lambda v: banded_stiffness(v, model, contact),
        1e-9,
    )

    assert worst < 1e-9
    assert updates <= 4
    assert np.abs(np.asarray(solved - u)).max() < 1e-12


def test_newton_and_settling_agree_on_a_wire_pressed_by_a_pin() -> None:
    """Pressed 20 µm sideways by a pin, solved by Newton and by dynamic relaxation."""
    u, model, contact = stretched_on_a_pin(20e-6)
    solved, updates, worst = newton_solve(
        u,
        lambda v: total_energy(v, model, contact),
        lambda v: out_of_balance(v, model, contact),
        lambda v: banded_stiffness(v, model, contact),
        1e-7,
    )
    time_step = stable_time_step(highest_frequency(u, model), safety=0.7)
    slowest = math.pi * math.sqrt(TENSION_N / (DENSITY_KG_PER_M3 * math.pi * RADIUS_M**2))
    state = (u, jnp.zeros_like(u))
    settled, _, _ = settle(state, model, contact, time_step, 2 * slowest / LENGTH_M, 1e-6, 60000)

    assert worst < 1e-7
    assert updates <= 15
    assert np.abs(np.asarray(solved[:, 1] - u[:, 1])).max() > 1e-6  # the pin moved it
    assert np.abs(np.asarray(solved - settled[0])).max() < 1e-10
