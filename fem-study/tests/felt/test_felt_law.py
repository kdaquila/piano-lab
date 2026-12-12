import math
from collections.abc import Callable

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.felt.carried_stresses import carried_stresses
from fem_study.felt.felt_point_compressions import felt_point_compressions
from fem_study.felt.felt_step_energy import felt_step_energy
from fem_study.felt.instant_stresses import instant_stresses
from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.step_fraction import step_fraction
from fem_study.felt.types.felt_law import FeltLaw
from fem_study.felt.updated_memory import updated_memory
from fem_study.materials.hammer_felt import (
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
)
TAU = RELAXATION_TIME_S
SIDE_M = 10e-3


def squeeze(c: float) -> jnp.ndarray:
    """The compressions of a point squeezed by c along its third axis only."""
    return jnp.array([0.0, 0.0, c])


def stepped_stresses(compressions: np.ndarray, time_step_s: float, law: FeltLaw) -> np.ndarray:
    """The third axis's stress after each step, by the hereditary update: (1 - γ)·q + H."""
    memory = jnp.zeros(3)
    instant = instant_stresses(squeeze(float(compressions[0])), law)
    out = [float((1 - law.hereditary_amplitude) * instant[2] + memory[2])]
    for c in compressions[1:]:
        after = instant_stresses(squeeze(float(c)), law)
        memory = updated_memory(memory, instant, after, law, time_step_s)
        instant = after
        out.append(float((1 - law.hereditary_amplitude) * instant[2] + memory[2]))
    return np.array(out)


def stulov_stresses(
    times_s: np.ndarray, history: Callable[[np.ndarray], np.ndarray], law: FeltLaw, refine: int = 50
) -> np.ndarray:
    """Stulov's law σ = E_d·[cᵖ - (γ/τ₀)∫cᵖ·e^((ξ-t)/τ₀)dξ] by a fine trapezoid rule."""
    fine = np.linspace(times_s[0], times_s[-1], (len(times_s) - 1) * refine + 1)
    f = np.maximum(history(fine), 0.0) ** law.exponent
    h = fine[1] - fine[0]
    decay = math.exp(-h / law.relaxation_time_s)
    integral = np.zeros_like(fine)
    for k in range(1, len(fine)):
        integral[k] = integral[k - 1] * decay + 0.5 * h * (f[k - 1] * decay + f[k])
    sigma = law.instant_modulus_pa * (
        f - law.hereditary_amplitude / law.relaxation_time_s * integral
    )
    return sigma[::refine]


def pulse(t: np.ndarray) -> np.ndarray:
    """A smooth squeeze to 15% and back over 10 relaxation times."""
    return 0.15 * np.sin(np.pi * np.clip(t / (10 * TAU), 0, 1)) ** 2


def test_the_stepped_memory_follows_stulovs_integral() -> None:
    """The one-variable update reproduces Stulov's hereditary integral through a squeeze."""
    times = np.linspace(0, 12 * TAU, 601)
    stepped = stepped_stresses(pulse(times), times[1] - times[0], LAW)
    exact = stulov_stresses(times, pulse, LAW)
    assert np.max(np.abs(stepped - exact)) < 1e-3 * np.max(np.abs(exact))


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
    elastic = FeltLaw(INSTANT_MODULUS_PA, EXPONENT, 0.0, TAU, 0.0, 0.0)
    lost = np.trapezoid(stepped_stresses(c, times[1] - times[0], LAW), c)
    lost_elastic = np.trapezoid(stepped_stresses(c, times[1] - times[0], elastic), c)
    stored_peak = INSTANT_MODULUS_PA * 0.15 ** (EXPONENT + 1) / (EXPONENT + 1)
    assert lost > 0.05 * stored_peak
    assert abs(lost_elastic) < 1e-6 * stored_peak


def test_the_step_potential_gives_the_stepped_stress() -> None:
    """-λ·∂Π/∂E_zz at the step's end equals (1 - γ)·qₙ₊₁ + Hₙ₊₁ from the update."""
    dt = 0.3 * TAU
    memory = jnp.array([0.0, 0.0, 2.0e4])
    before = instant_stresses(squeeze(0.08), LAW)
    after_c = 0.1
    after = instant_stresses(squeeze(after_c), LAW)
    expected = (1 - HEREDITARY_AMPLITUDE) * after[2] + updated_memory(
        memory, before, after, LAW, dt
    )[2]
    carried = carried_stresses(memory, before, LAW, dt)
    stretch = 1 - after_c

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
    memory = jnp.zeros((1, 27, 3))
    displacements = jnp.zeros((27, 3))
    instant = instant_stresses(felt_point_compressions(displacements, geometry, axes), LAW)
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
        after = instant_stresses(felt_point_compressions(displacements, geometry, axes), LAW)
        memory = updated_memory(memory, instant, after, LAW, time_step_s)
        instant = after
        top_force = -float(jnp.sum(jax.grad(energy)(u).reshape(27, 3)[top, 2]))
        stresses.append(top_force / SIDE_M**2)
    return np.array(stresses)


def test_a_felt_cube_squeezes_alike_confined_or_free() -> None:
    """With Poisson's ratio 0, confined and free cubes carry the material point's stress."""
    c = np.concatenate([np.linspace(0, 0.15, 8), np.full(3, 0.15), np.linspace(0.15, 0.1, 4)])
    dt = 0.5 * TAU
    confined = squeezed_cube(c, dt, confined=True)
    free = squeezed_cube(c, dt, confined=False)
    point = stepped_stresses(c, dt, LAW)[1:]
    assert np.max(np.abs(confined - point)) < 1e-9 * np.max(np.abs(point))
    assert np.max(np.abs(free - point)) < 1e-9 * np.max(np.abs(point))
