import math
from collections.abc import Callable

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.felt.carried_stresses import carried_stresses
from fem_study.felt.felt_point_stretches import felt_point_stretches
from fem_study.felt.felt_step_energy import felt_step_energy
from fem_study.felt.squeeze_pk2_stress import squeeze_pk2_stress
from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.step_fraction import step_fraction
from fem_study.felt.types.felt_law import FeltLaw
from fem_study.felt.updated_memory import updated_memory
from fem_study.materials.hammer_felt import (
    BASE_MODULUS_PA,
    EXPONENT,
    HEREDITARY_AMPLITUDE,
    INSTANT_MODULUS_PA,
    RELAXATION_TIME_S,
    SHEAR_MODULUS_PA,
    TENSION_MODULUS_PA,
)
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.reference_geometry import reference_geometry

LAW = FeltLaw(
    instant_modulus_pa=INSTANT_MODULUS_PA,
    exponent=EXPONENT,
    hereditary_amplitude=HEREDITARY_AMPLITUDE,
    relaxation_time_s=RELAXATION_TIME_S,
    tension_modulus_pa=TENSION_MODULUS_PA,
    shear_modulus_pa=SHEAR_MODULUS_PA,
    base_modulus_pa=BASE_MODULUS_PA,
)
TAU = RELAXATION_TIME_S
SIDE_M = 10e-3


def squeeze(c: float) -> jnp.ndarray:
    """The stretch tensor of a point squeezed by c along its third axis only."""
    return jnp.diag(jnp.array([1.0, 1.0, 1.0 - c]))


def stepped_stresses(compressions: np.ndarray, time_step_s: float, law: FeltLaw) -> np.ndarray:
    """The third axis's nominal stress after each step, by the update: μ·((1 - γ)·S + H).

    S and H are paired with the strain E, so the force per slack area is μ times them.
    """
    gamma = law.hereditary_amplitude
    memory = jnp.zeros((3, 3))
    instant = squeeze_pk2_stress(squeeze(float(compressions[0])), law)
    out = [float((1 - compressions[0]) * ((1 - gamma) * instant[2, 2] + memory[2, 2]))]
    for c in compressions[1:]:
        after = squeeze_pk2_stress(squeeze(float(c)), law)
        memory = updated_memory(memory, instant, after, law, time_step_s)
        instant = after
        out.append(float((1 - c) * ((1 - gamma) * instant[2, 2] + memory[2, 2])))
    return np.array(out)


def stulov_stresses(
    times_s: np.ndarray,
    history: Callable[[np.ndarray], np.ndarray],
    law: FeltLaw,
    simo: bool = False,
    refine: int = 50,
) -> np.ndarray:
    """Stulov's law σ = E_d·[cᵖ - (γ/τ₀)∫cᵖ·e^((ξ-t)/τ₀)dξ] by a fine trapezoid rule.

    With simo, the same law for the stress paired with E, cᵖ/μ, turned back into a force
    per slack area: σ = μ·E_d·[cᵖ/μ - (γ/τ₀)∫cᵖ/μ·e^((ξ-t)/τ₀)dξ], with μ = 1 - c.
    """
    fine = np.linspace(times_s[0], times_s[-1], (len(times_s) - 1) * refine + 1)
    c = np.maximum(history(fine), 0.0)
    stretch = 1 - c if simo else np.ones_like(c)
    f = c**law.exponent / stretch
    h = fine[1] - fine[0]
    decay = math.exp(-h / law.relaxation_time_s)
    integral = np.zeros_like(fine)
    for k in range(1, len(fine)):
        integral[k] = integral[k - 1] * decay + 0.5 * h * (f[k - 1] * decay + f[k])
    sigma = (
        stretch
        * law.instant_modulus_pa
        * (f - law.hereditary_amplitude / law.relaxation_time_s * integral)
    )
    return sigma[::refine]


def pulse(t: np.ndarray) -> np.ndarray:
    """A smooth squeeze to 15% and back over 10 relaxation times."""
    return 0.15 * np.sin(np.pi * np.clip(t / (10 * TAU), 0, 1)) ** 2


def test_the_stepped_memory_follows_its_hereditary_integral() -> None:
    """The one-variable update reproduces the hereditary integral of S through a squeeze."""
    times = np.linspace(0, 12 * TAU, 601)
    stepped = stepped_stresses(pulse(times), times[1] - times[0], LAW)
    exact = stulov_stresses(times, pulse, LAW, simo=True)
    assert np.max(np.abs(stepped - exact)) < 1e-3 * np.max(np.abs(exact))


def test_remembering_s_stays_near_stulovs_law() -> None:
    """Remembering S, not Stulov's T, changes a 6% squeeze by under 5% of its peak stress.

    It is 10% for the 15% pulse: with γ near 1 the memory almost cancels the instant
    stress on release, so a small change in the memory is a bigger share of what's left.
    """
    times = np.linspace(0, 12 * TAU, 601)
    stepped = stepped_stresses(pulse(times) * 0.4, times[1] - times[0], LAW)
    stulov = stulov_stresses(times, lambda t: pulse(t) * 0.4, LAW)
    assert np.max(np.abs(stepped - stulov)) < 0.05 * np.max(np.abs(stulov))


def test_fast_squeezes_meet_the_instant_stiffness_and_slow_ones_the_static() -> None:
    """A squeeze in 1% of τ₀ meets E_d·cᵖ; one over 10⁵·τ₀ meets (1 - γ)·E_d·cᵖ."""
    c = np.linspace(0, 0.1, 101)
    instant = INSTANT_MODULUS_PA * 0.1**EXPONENT
    fast = stepped_stresses(c, 0.01 * TAU / 100, LAW)[-1]
    slow = stepped_stresses(c, 1e5 * TAU / 100, LAW)[-1]
    assert abs(fast / instant - 1) < 0.01
    assert abs(slow / ((1 - HEREDITARY_AMPLITUDE) * instant) - 1) < 0.01


def test_a_squeeze_and_release_loses_energy_only_with_memory() -> None:
    """∮σ dc > 0 around a squeeze with γ = 0.99, and about 0 with γ = 0 (no memory)."""
    times = np.linspace(0, 10 * TAU, 2001)
    c = pulse(times)
    elastic = FeltLaw(INSTANT_MODULUS_PA, EXPONENT, 0.0, TAU, 0.0, 0.0, 0.0)
    lost = np.trapezoid(stepped_stresses(c, times[1] - times[0], LAW), c)
    lost_elastic = np.trapezoid(stepped_stresses(c, times[1] - times[0], elastic), c)
    stored_peak = INSTANT_MODULUS_PA * 0.15 ** (EXPONENT + 1) / (EXPONENT + 1)
    assert lost > 0.05 * stored_peak
    assert abs(lost_elastic) < 1e-6 * stored_peak


def test_the_step_potential_gives_the_stepped_stress() -> None:
    """-λ·∂Π/∂E_zz at the step's end is λ·((1 - γ)·Sₙ₊₁ + Hₙ₊₁) from the update, plus E₀·c."""
    dt = 0.3 * TAU
    memory = jnp.zeros((3, 3)).at[2, 2].set(2.0e4)
    before = squeeze_pk2_stress(squeeze(0.08), LAW)
    after_c = 0.1
    stretch = 1 - after_c
    after = squeeze_pk2_stress(squeeze(after_c), LAW)
    expected = (
        stretch
        * (
            (1 - HEREDITARY_AMPLITUDE) * after[2, 2]
            + updated_memory(memory, before, after, LAW, dt)[2, 2]
        )
        + BASE_MODULUS_PA * after_c
    )
    carried = carried_stresses(memory, before, LAW, dt)

    def density(e_zz: jnp.ndarray) -> jnp.ndarray:
        """The step potential of a point stretched by E_zz alone."""
        strains = jnp.zeros((3, 3)).at[2, 2].set(e_zz)
        return step_energy_density(strains, jnp.eye(3), carried, LAW, step_fraction(LAW, dt))

    slope = jax.grad(density)(jnp.asarray(0.5 * (stretch**2 - 1)))
    assert abs(float(-stretch * slope) / float(expected) - 1) < 1e-12


def one_brick() -> WireMesh:
    """A 10 mm felt cube as one 27-node brick, node (a, b, c) at (a, b, c)·5 mm."""
    lattice = [(a, b, c) for c in range(3) for b in range(3) for a in range(3)]
    nodes = np.array(lattice, dtype=np.float64) * SIDE_M / 2
    return WireMesh(nodes_m=nodes, elements=np.arange(27)[None, :])


def squeezed_cube(compressions: np.ndarray, time_step_s: float, confined: bool) -> np.ndarray:
    """The nominal stress on the cube's top face through a squeeze history, in pascals.

    The bottom face is held up and down, and the faces at x = 0 and y = 0 are symmetry
    planes. Confined: no node moves sideways; unconfined: the other two sides are free.
    The top face is pressed down by c·side; the rest is solved by Newton's method.
    """
    mesh = one_brick()
    geometry = reference_geometry(mesh)
    lattice = np.round(mesh.nodes_m / (SIDE_M / 2)).astype(int)
    held = np.zeros((27, 3), dtype=bool)
    held[:, 0] = lattice[:, 0] == 0
    held[:, 1] = lattice[:, 1] == 0
    held[:, 2] = lattice[:, 2] != 1
    if confined:
        held[:, :2] = True
    top = lattice[:, 2] == 2
    axes = jnp.broadcast_to(jnp.eye(3), (1, 27, 3, 3))
    memory = jnp.zeros((1, 27, 3, 3))
    displacements = jnp.zeros((27, 3))
    instant = squeeze_pk2_stress(felt_point_stretches(displacements, geometry), LAW)
    fraction = step_fraction(LAW, time_step_s)
    stresses = []
    for c in compressions[1:]:
        carried = carried_stresses(memory, instant, LAW, time_step_s)

        def energy(u: jnp.ndarray, carried: jnp.ndarray = carried) -> jnp.ndarray:
            """The cube's step potential."""
            return felt_step_energy(u.reshape(27, 3), geometry, axes, carried, LAW, fraction)

        u = displacements.at[top, 2].set(-c * SIDE_M).ravel()
        free = ~held.ravel()
        for _ in range(30):
            gradient = jax.grad(energy)(u)
            if float(jnp.max(jnp.abs(gradient[free]))) < 1e-9:
                break
            hessian = jax.hessian(energy)(u)[np.ix_(free, free)]
            u = u.at[free].add(-jnp.linalg.solve(hessian, gradient[free]))
        displacements = u.reshape(27, 3)
        after = squeeze_pk2_stress(felt_point_stretches(displacements, geometry), LAW)
        memory = updated_memory(memory, instant, after, LAW, time_step_s)
        instant = after
        top_force = -float(jnp.sum(jax.grad(energy)(u).reshape(27, 3)[top, 2]))
        stresses.append(top_force / SIDE_M**2)
    return np.array(stresses)


def test_a_felt_cube_squeezes_alike_confined_or_free() -> None:
    """With Poisson's ratio 0, confined and free cubes carry the material point's stress.

    The point's stress is the hereditary one plus the small-strain spring's E₀·c.
    """
    c = np.concatenate([np.linspace(0, 0.15, 8), np.full(3, 0.15), np.linspace(0.15, 0.1, 4)])
    dt = 0.5 * TAU
    confined = squeezed_cube(c, dt, confined=True)
    free = squeezed_cube(c, dt, confined=False)
    point = stepped_stresses(c, dt, LAW)[1:] + BASE_MODULUS_PA * c[1:]
    assert np.max(np.abs(confined - point)) < 1e-9 * np.max(np.abs(point))
    assert np.max(np.abs(free - point)) < 1e-9 * np.max(np.abs(point))
