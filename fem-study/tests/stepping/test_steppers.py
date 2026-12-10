import jax.numpy as jnp
import numpy as np
import pytest

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.stepping.explicit_run import explicit_run
from fem_study.stepping.explicit_step import State
from fem_study.stepping.highest_frequency import highest_frequency
from fem_study.stepping.newmark_banded_step import newmark_banded_step
from fem_study.stepping.newmark_factor import newmark_factor
from fem_study.stepping.newmark_step import newmark_step
from fem_study.stepping.plucked_wire import plucked_wire
from fem_study.stepping.stable_time_step import stable_time_step
from fem_study.stepping.total_energy import total_energy
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.strings.middle_c import DIAMETER_M
from fem_study.theory.lame_lambda import lame_lambda

LAMBDA_PA = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
RADIUS_M = DIAMETER_M / 2


def small_wire(force_dtype: type = np.float64) -> tuple[State, SolidModel]:
    """A 20 mm wire of 2 mm elements, tensioned as middle C and plucked by 0.1 mm."""
    mesh = extrude_section(o_grid_section(RADIUS_M, 0.4 * RADIUS_M), np.linspace(0, 0.02, 11))
    return plucked_wire(
        mesh, 4.6e-3, 1e-4, DENSITY_KG_PER_M3, LAMBDA_PA, SHEAR_MODULUS_PA, force_dtype
    )


def test_the_masses_add_up_to_the_wires_mass_and_are_all_positive() -> None:
    """Σ mₙ = ρ·V, with no zero or negative shares (27-node bricks)."""
    mesh = middle_c_wire_mesh()
    masses = lumped_masses(mesh, DENSITY_KG_PER_M3)
    x = mesh.nodes_m[:, 0]
    expected = DENSITY_KG_PER_M3 * np.pi * RADIUS_M**2 * (x.max() - x.min())

    assert masses.sum() == pytest.approx(expected, rel=1e-3)
    assert masses.min() > 0


def test_explicit_steps_conserve_energy() -> None:
    """4,000 steps at 80% of the stable limit: energy wobbles in a narrow band, never drifts.

    The method exactly conserves a "shadow" energy slightly different from the true one,
    so the true energy oscillates (here by up to about 2 parts in 10⁴) but doesn't creep:
    the first and second halves of the run average the same.
    """
    state, model = small_wire()
    dt = stable_time_step(highest_frequency(state[0], model))
    start = float(total_energy(state[0], state[1], model))

    energies = []
    for _ in range(40):
        state = explicit_run(state, model, dt, 100)
        energies.append(float(total_energy(state[0], state[1], model)))
    relative = np.array(energies) / start - 1

    assert np.max(np.abs(relative)) < 5e-4
    assert abs(relative[20:].mean() - relative[:20].mean()) < 2e-5


def test_explicit_steps_blow_up_past_the_stable_limit() -> None:
    """At 1.5 times the limit 2/ω_max the energy explodes: ω_max really is the limit."""
    state, model = small_wire()
    dt = stable_time_step(highest_frequency(state[0], model), safety=1.5)
    start = float(total_energy(state[0], state[1], model))

    state = explicit_run(state, model, dt, 500)

    assert not float(total_energy(state[0], state[1], model)) < 10 * start


def test_implicit_and_explicit_steps_agree() -> None:
    """Over the same 2 µs, Newmark with 20 steps and the explicit method with hundreds match."""
    state, model = small_wire()
    dt = stable_time_step(highest_frequency(state[0], model))
    explicit_steps = 400
    explicit = explicit_run(state, model, dt, explicit_steps)

    implicit = state
    for _ in range(20):
        implicit, _, _ = newmark_step(implicit, model, explicit_steps * dt / 20, 1e-10)

    lift = float(jnp.max(jnp.abs(state[0][:, 2])))
    assert float(jnp.max(jnp.abs(implicit[0] - explicit[0]))) < 0.01 * lift


def test_a_stored_factor_gives_the_same_implicit_steps() -> None:
    """Newmark solved with one stored banded factor matches Newmark solved by CG, step by step.

    The factor is made once at the start and reused for all 20 steps (modified Newton), so
    this also checks that a factor going out of date only costs solves, not accuracy.
    """
    state, model = small_wire()
    dt = 400 * stable_time_step(highest_frequency(state[0], model)) / 20
    factor = newmark_factor(state[0], model, None, dt)
    banded, iterative = state, state
    most = 0
    for _ in range(20):
        banded, solves = newmark_banded_step(banded, model, dt, factor, 1e-10)
        iterative, _, _ = newmark_step(iterative, model, dt, 1e-10)
        most = max(most, solves)

    lift = float(jnp.max(jnp.abs(state[0][:, 2])))
    assert float(jnp.max(jnp.abs(banded[0] - iterative[0]))) < 1e-7 * lift
    assert 0 < most < 20


def test_mixed_precision_follows_64_bit_and_conserves_energy() -> None:
    """Forces in 32-bit, state in 64-bit: 2,000 steps track the all-64-bit run closely.

    The motion agrees to a part in 10⁴ of the pluck, and the energy keeps to the same
    narrow band as in 64-bit, with no drift.
    """
    full, model = small_wire()
    mixed, mixed_model = small_wire(np.float32)
    dt = stable_time_step(highest_frequency(full[0], model))
    start = float(total_energy(full[0], full[1], model))

    energies = []
    for _ in range(20):
        full = explicit_run(full, model, dt, 100)
        mixed = explicit_run(mixed, mixed_model, dt, 100)
        energies.append(float(total_energy(mixed[0], mixed[1], mixed_model)))
    relative = np.array(energies) / start - 1

    pluck_m = 1e-4
    assert float(jnp.max(jnp.abs(mixed[0] - full[0]))) < 1e-4 * pluck_m
    assert np.max(np.abs(relative)) < 5e-4
    assert abs(relative[10:].mean() - relative[:10].mean()) < 2e-5
