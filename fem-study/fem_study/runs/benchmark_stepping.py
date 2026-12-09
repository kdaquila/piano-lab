import sys
import time

import jax
import numpy as np

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.extrude_section import extrude_section
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.mesh.o_grid_section import o_grid_section
from fem_study.mesh.settings import FINE_ELEMENT_LENGTH_M, INNER_SQUARE_FRACTION
from fem_study.stepping.explicit_run import explicit_run
from fem_study.stepping.highest_frequency import highest_frequency
from fem_study.stepping.newmark_step import newmark_step
from fem_study.stepping.plucked_wire import plucked_wire
from fem_study.stepping.stable_time_step import stable_time_step
from fem_study.stepping.stiffness_product import stiffness_product
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.prestrain import prestrain

# The implicit step, chosen for accuracy: Newmark's method stretches a mode's period by about
# (ωΔt)²/12 (Hughes 2000, section 9.1), and keeping that under 1 cent (5.8e-4) up to 10 kHz
# needs ωΔt ≤ 0.083, so Δt ≤ 0.083 / (2π·10 kHz) ≈ 1.3 µs.
IMPLICIT_TIME_STEP_S: float = 1.3e-6

# The full wire's pluck height, in metres, and the short piece's length.
PLUCK_M: float = 5e-4
PIECE_M: float = 0.02


def benchmark_stepping(precision: str) -> None:
    """Estimate both steppers' cost per second of sound on middle C, "64"-bit or "mixed".

    Two things set the cost: what one force evaluation (or stiffness product) costs on the
    full mesh, timed directly; and how many of them a step needs and how short the step
    must be, which depend only on the smallest elements and so are measured on a short piece
    of wire made of them (20 mm of 0.2 mm elements), in seconds instead of hours. "mixed"
    keeps the state in 64-bit and does the force arithmetic in 32-bit
    (stepping/solid_forces.py). Run from fem-study/:
    uv run python -u -m fem_study.runs.benchmark_stepping 64 (or mixed).
    """
    jax.config.update("jax_enable_x64", True)
    dtype = np.float64 if precision == "64" else np.float32
    lame = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
    strain = prestrain(TENSION_N, YOUNG_MODULUS_PA, cross_section_area(DIAMETER_M))
    print(f"--- {precision}, {jax.devices()[0]} ---")

    mesh = middle_c_wire_mesh()
    state, model = plucked_wire(
        mesh, strain, PLUCK_M, DENSITY_KG_PER_M3, lame, SHEAR_MODULUS_PA, dtype
    )
    explicit_run(state, model, 1e-9, 10)[0].block_until_ready()  # compile
    start = time.perf_counter()
    explicit_run(state, model, 1e-9, 50)[0].block_until_ready()
    force_s = (time.perf_counter() - start) / 50
    stiffness_product(state[0], state[1] + 1.0, model).block_until_ready()  # compile
    start = time.perf_counter()
    for _ in range(10):
        stiffness_product(state[0], state[1] + 1.0, model).block_until_ready()
    product_s = (time.perf_counter() - start) / 10
    print(f"full mesh: explicit step {1e3 * force_s:.1f} ms, ", end="")
    print(f"stiffness product {1e3 * product_s:.1f} ms")

    radius = DIAMETER_M / 2
    boundaries = np.arange(0.0, PIECE_M + 1e-9, FINE_ELEMENT_LENGTH_M)
    piece = extrude_section(o_grid_section(radius, INNER_SQUARE_FRACTION * radius), boundaries)
    lift = PLUCK_M * PIECE_M / (mesh.nodes_m[:, 0].max() - mesh.nodes_m[:, 0].min())
    state, model = plucked_wire(
        piece, strain, lift, DENSITY_KG_PER_M3, lame, SHEAR_MODULUS_PA, dtype
    )
    omega = highest_frequency(state[0], model)
    dt = stable_time_step(omega)
    days = force_s / dt / 86400
    print(f"piece: highest frequency {omega / (2 * np.pi) / 1e6:.2f} MHz, explicit step {dt:.3g} s")
    print(f"EXPLICIT: {1 / dt:.3g} steps per second of sound, {days:.1f} days per second of sound")

    tolerance = 1e-8 if precision == "64" else 1e-5
    for step in range(3):
        state, newton, cg = newmark_step(
            state, model, IMPLICIT_TIME_STEP_S, tolerance, verbose=True
        )
        print(
            f"piece: implicit step {step + 1}, {newton} Newton, {cg} conjugate-gradient iterations"
        )
    per_step_s = newton * force_s + cg * product_s
    days = per_step_s / IMPLICIT_TIME_STEP_S / 86400
    print(f"IMPLICIT: step {IMPLICIT_TIME_STEP_S:.3g} s, ", end="")
    print(f"about {per_step_s:.0f} s per step on the full mesh")
    print(f"IMPLICIT: {days:.1f} days per second of sound")


if __name__ == "__main__":
    benchmark_stepping(sys.argv[1])
