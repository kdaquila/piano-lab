import sys
import time
from pathlib import Path

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, YOUNG_MODULUS_PA
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.stepping.highest_frequency import highest_frequency
from fem_study.stepping.stable_time_step import stable_time_step
from fem_study.stringing.middle_c_path_vertices import middle_c_path_vertices
from fem_study.stringing.middle_c_strung_start import middle_c_strung_start
from fem_study.stringing.settle import settle
from fem_study.stringing.speaking_tension import speaking_tension
from fem_study.strings.middle_c import DIAMETER_M, LENGTH_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.ideal_string_frequency import ideal_string_frequency
from fem_study.theory.linear_density import linear_density
from fem_study.theory.wave_speed import wave_speed

# Settled when no node is pushed by more than this, in newtons: about 1e-4 of the tension.
TOLERANCE_N: float = 0.05

# How settled the wire must be before its tension is read and the tuning pin turned, in N.
ROUGH_N: float = 1.0

# Tuned when the speaking length's tension is this close to 741 N, in newtons.
TUNING_N: float = 0.2

# Steps between saves of the settling wire.
CHECKPOINT_STEPS: int = 20000

# Where the strung wire is saved, under fem-study/.
OUTPUT: Path = Path("results/stringing/middle_c_strung.npz")


def string_middle_c(max_steps: int, resume: bool) -> None:
    """String middle C: settle the wire on its supports, turning the tuning pin to 741 N.

    Starts from the wire laid along its bent path (stringing/middle_c_strung_start.py) and
    settles it (stringing/settle.py), saving to OUTPUT every CHECKPOINT_STEPS; with
    resume, starts from the saved wire instead. Once roughly settled (ROUGH_N), it reads
    the speaking length's tension and turns the tuning pin: the held end is pulled along
    the wire by ΔT·L/(EA), the stretch the missing tension needs. Within TUNING_N of 741 N,
    it settles fully (TOLERANCE_N) and stops; or after max_steps.
    The drag (stringing/relaxation_step.py) critically damps the slowest motion settling
    needs, the speaking length's sideways fundamental, ω = 2π·262 Hz; every other mode
    then decays at least as fast, about e-fold per 70,000 steps. The forces are worked out
    in 64-bit: in 32-bit, rounding millimetre displacements adds strain noise of about
    1e-6 that acts as a random force, and the fast vibrations, which the drag barely
    touches, soak it up and grow.
    Run from fem-study/ (hours), with "resume" to continue from the last save:
    uv run python -u -m fem_study.runs.string_middle_c 1000000
    """
    jax.config.update("jax_enable_x64", True)
    mesh = middle_c_wire_mesh()
    start, model, contact = middle_c_strung_start(mesh, np.float64)
    displacements = jnp.asarray(np.load(OUTPUT)["displacements_m"] if resume else start)
    time_step = stable_time_step(highest_frequency(displacements, model), safety=0.7)
    area = cross_section_area(DIAMETER_M)
    speed = wave_speed(TENSION_N, linear_density(DENSITY_KG_PER_M3, area))
    damping = 2 * 2 * np.pi * ideal_string_frequency(speed, LENGTH_M)
    print(f"time step {time_step:.3g} s, drag {damping:.4g} per s")

    x = mesh.nodes_m[:, 0]
    slack_length = float(x.max() - x.min())
    tuning_end = np.isclose(x, x.min())
    vertices = middle_c_path_vertices()
    outward = (vertices[0] - vertices[1]) / np.linalg.norm(vertices[0] - vertices[1])
    middles = x[mesh.elements[::12, 13]]
    speaking = (middles > 0.01) & (middles < 0.64)
    stiffness = YOUNG_MODULUS_PA * area

    state = (displacements, jnp.zeros_like(displacements))
    began, total, tolerance = time.perf_counter(), 0, ROUGH_N
    while total < max_steps:
        state, steps, worst = settle(
            state, model, contact, time_step, damping, tolerance, CHECKPOINT_STEPS
        )
        total += steps
        tension = speaking_tension(state[0], mesh, model)[speaking]
        took = time.perf_counter() - began
        print(f"{total} steps, {took:.0f} s: tension {tension.mean():.3f} N", end="")
        print(f" (spread {np.ptp(tension):.3f} N), largest force {worst:.3g} N")
        np.savez(OUTPUT, displacements_m=np.asarray(state[0]), steps=total, tension_n=tension)
        close = abs(tension.mean() - TENSION_N) < TUNING_N
        if worst < tolerance and close and tolerance == TOLERANCE_N:
            print("settled and tuned")
            break
        if worst < tolerance and not close:
            pull = (TENSION_N - tension.mean()) * slack_length / stiffness
            print(f"turning the tuning pin: pulling its end {pull * 1e6:.2f} µm")
            state = (state[0].at[tuning_end].add(jnp.asarray(pull * outward)), state[1])
            tolerance = ROUGH_N
        elif worst < tolerance:
            tolerance = TOLERANCE_N
    print(f"saved {OUTPUT}")


if __name__ == "__main__":
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    string_middle_c(int(sys.argv[1]), sys.argv[2:] == ["resume"])
