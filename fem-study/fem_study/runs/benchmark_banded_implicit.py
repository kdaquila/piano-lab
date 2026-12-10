import time

import jax
import numpy as np
from scipy.linalg import cho_solve_banded

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.runs.benchmark_stepping import IMPLICIT_TIME_STEP_S, PLUCK_M
from fem_study.stepping.newmark_banded_step import newmark_banded_step
from fem_study.stepping.newmark_factor import newmark_factor
from fem_study.stepping.plucked_wire import plucked_wire
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.prestrain import prestrain

# Implicit steps timed, all with the one factor made before the first.
STEPS: int = 40


def benchmark_banded_implicit() -> None:
    """Time implicit stepping with a stored banded factor on the full straight wire, in 64-bit.

    The wire is middle C's full mesh, stretched to its tension between held ends and
    plucked into a half-sine (stepping/plucked_wire.py): no supports, so it waits on no
    stringing decisions. Times making the factor of 4M/Δt² + K once
    (stepping/newmark_factor.py), one solve with it, and STEPS implicit steps reusing it
    (stepping/newmark_banded_step.py) at the 1.3 µs step chosen for 1-cent accuracy up
    to 10 kHz, then scales to a second of sound. Run from fem-study/:
    uv run python -u -m fem_study.runs.benchmark_banded_implicit
    """
    jax.config.update("jax_enable_x64", True)
    lame = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
    strain = prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))
    state, model = plucked_wire(
        middle_c_wire_mesh(), strain, PLUCK_M, DENSITY_KG_PER_M3, lame, SHEAR_MODULUS_PA
    )
    dt = IMPLICIT_TIME_STEP_S

    newmark_factor(state[0], model, None, dt)  # compile
    start = time.perf_counter()
    factor = newmark_factor(state[0], model, None, dt)
    factor_s = time.perf_counter() - start
    print(f"factor of 4M/dt^2 + K: {factor_s:.1f} s, band {factor.shape[0]} x {factor.shape[1]}")
    rhs = np.ones(factor.shape[1])
    cho_solve_banded((factor, False), rhs)
    start = time.perf_counter()
    for _ in range(5):
        cho_solve_banded((factor, False), rhs)
    print(f"one solve with it: {(time.perf_counter() - start) / 5 * 1e3:.0f} ms")

    newmark_banded_step(state, model, dt, factor, 1e-8)  # compile
    start = time.perf_counter()
    counts = []
    for _ in range(STEPS):
        state, solves = newmark_banded_step(state, model, dt, factor, 1e-8)
        counts.append(solves)
    per_step_s = (time.perf_counter() - start) / STEPS
    print(f"{STEPS} steps: solves per step {min(counts)}-{max(counts)}, ", end="")
    print(f"mean {np.mean(counts):.2f}, {per_step_s * 1e3:.0f} ms per step")
    steps_per_second = 1 / dt
    days = per_step_s * steps_per_second / 86400
    print(f"IMPLICIT, stored factor: {steps_per_second:.3g} steps per second of sound, ", end="")
    print(f"{days:.1f} days per second of sound (plus any refactorising)")


if __name__ == "__main__":
    benchmark_banded_implicit()
