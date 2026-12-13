import jax.numpy as jnp
import numpy as np
from hypothesis import given, settings
from hypothesis import strategies as st

from fem_study.felt.carried_stresses import carried_stresses
from fem_study.felt.felt_moduli import felt_moduli
from fem_study.felt.squeeze_pk2_stress import squeeze_pk2_stress
from fem_study.felt.step_fraction import step_fraction
from fem_study.felt.stretch_tensor import stretch_tensor
from fem_study.felt.types.felt_law import FeltLaw
from fem_study.felt.updated_memory import updated_memory
from fem_study.felt.weakest_wave_stiffness import weakest_wave_stiffness

# The steep law the drop fit found (p ≈ 7.8), with the small-strain modulus E₀.
LAW = FeltLaw(9.724e18, 7.817, 0.99292, 2.064e-6, 10e6, 5e6, 0.6e6)
# The squeeze stress the felt must stay stable up to: a loud blow is tens of MPa.
CAP_PA = 100e6
FAST, SLOW = 1.0, 1 - LAW.hereditary_amplitude

# The deepest squeeze whose instant stress stays under the cap, c = (cap/E_d)^(1/p).
DEEPEST = (CAP_PA / LAW.instant_modulus_pa) ** (1 / LAW.exponent)
stretch = st.floats(1 - DEEPEST, 1.15)
unit = st.floats(-1.0, 1.0)


def rotation(q: tuple[float, float, float, float]) -> np.ndarray:
    """The rotation matrix of a quaternion (normalised here)."""
    w, x, y, z = np.array(q) / np.linalg.norm(q)
    return np.array(
        [
            [1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
            [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
            [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)],
        ]
    )


def deformation(
    stretches: tuple[float, float, float],
    turn: tuple[float, float, float, float],
    spin: tuple[float, float, float, float],
) -> np.ndarray:
    """F = R·diag(μ)·Qᵀ: principal stretches μ along directions Q, then a rotation R."""
    return rotation(spin) @ np.diag(stretches) @ rotation(turn).T


def instant_squeeze(stretches: tuple[float, float, float]) -> float:
    """The instant squeeze stress of the most squeezed direction, E_d·cᵖ, in pascals."""
    c = max(0.0, 1 - min(stretches))
    return LAW.instant_modulus_pa * c**LAW.exponent


def weakest(f: np.ndarray, carried: np.ndarray, fraction: float) -> float:
    """The weakest wave stiffness of the felt in this state, in pascals."""
    moduli = felt_moduli(jnp.asarray(f), jnp.eye(3), jnp.asarray(carried), LAW, fraction)
    return weakest_wave_stiffness(np.asarray(moduli))[0]


quaternion = st.tuples(unit, unit, unit, unit).filter(lambda q: np.linalg.norm(q) > 0.1)


@settings(max_examples=300, deadline=None)
@given(
    st.tuples(stretch, stretch, stretch),
    quaternion,
    quaternion,
    st.sampled_from([FAST, 0.62, SLOW]),
)
def test_the_felt_is_stable_without_memory(
    stretches: tuple[float, float, float],
    turn: tuple[float, float, float, float],
    spin: tuple[float, float, float, float],
    fraction: float,
) -> None:
    """Any squeeze (under the cap), stretch and turn is stable."""
    f = deformation(stretches, turn, spin)
    assert weakest(f, np.zeros((3, 3)), fraction) > 0


step = st.tuples(
    st.tuples(stretch, stretch, stretch),
    quaternion,
    quaternion,
    st.sampled_from([0.1, 0.5, 1.0, 3.0]),
)


def history_state(
    steps: list[tuple[tuple[float, float, float], tuple, tuple, float]],
) -> tuple[np.ndarray, np.ndarray, float, float]:
    """The last deformation, the carried stress into it, its fraction and the peak squeeze.

    The felt starts at rest with no memory and goes through each step's deformation in
    turn, its time step a multiple of τ₀; the memory follows the felt law's own update.
    """
    tau = LAW.relaxation_time_s
    memory = jnp.zeros((3, 3))
    instant = jnp.zeros((3, 3))
    peak = 0.0
    carried, fraction, f = memory, FAST, np.eye(3)
    for stretches, turn, spin, multiple in steps:
        dt = multiple * tau
        f = deformation(stretches, turn, spin)
        carried = carried_stresses(memory, instant, LAW, dt)
        fraction = step_fraction(LAW, dt)
        after = squeeze_pk2_stress(stretch_tensor(jnp.asarray(f.T @ f)), LAW)
        memory = updated_memory(memory, instant, after, LAW, dt)
        instant = after
        peak = max(peak, instant_squeeze(stretches))
    return f, np.asarray(carried), fraction, peak


@settings(max_examples=200, deadline=None)
@given(st.lists(step, min_size=2, max_size=6))
def test_the_felt_is_stable_after_any_history(
    steps: list[tuple[tuple[float, float, float], tuple, tuple, float]],
) -> None:
    """After any history of turning squeezes, with the memory it builds, the felt is stable.

    Each step's squeeze can point anywhere, so the memory needn't line up with the last
    squeeze. Every squeeze stays under the cap.
    """
    f, carried, fraction, peak = history_state(steps)
    assert peak <= CAP_PA * (1 + 1e-9)
    assert weakest(f, carried, fraction) > 0
