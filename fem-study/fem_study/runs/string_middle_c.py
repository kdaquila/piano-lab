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
from fem_study.stringing.middle_c_strung_start import BEND_LENGTH_M, middle_c_strung_start
from fem_study.stringing.rounded_path import rounded_path
from fem_study.stringing.settle import settle
from fem_study.stringing.speaking_tension import speaking_tension
from fem_study.stringing.tuning_turn import tuning_turn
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
    the speaking length's tension and turns the tuning pin, pulling its end along the wire
    by ΔT·L/(EA), the stretch the missing tension needs, shared along the wire so as not to
    strike it (stringing/tuning_turn.py). Within TUNING_N of 741 N,
    it settles fully (TOLERANCE_N) and stops; or after max_steps.
    The drag (stringing/relaxation_step.py) critically damps the slowest motion settling
    needs, the speaking length's sideways fundamental, ω = 2π·262 Hz; every other mode
    then decays at least as fast, about e-fold per 70,000 steps. The forces are worked out
    in 64-bit: in 32-bit, rounding millimetre displacements adds strain noise of about
    1e-6 that acts as a random force, and the fast vibrations, which the drag barely
    touches, soak it up and grow.
    After a start or a tuning turn, a heavier drag first critically damps the wire's
    slowest stretching mode, π·√(E/ρ)/L ≈ 1.9e4 rad/s, for 7 of its decay times (about
    42,000 steps): it clears any stretching wave 12 times faster than the light drag would,
    while the slow sideways shapes, overdamped, wait. A wave struck by pulling only the
    tuning pin's end once took hours to fade under the light drag.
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
    x = mesh.nodes_m[:, 0]
    slack_length = float(x.max() - x.min())
    stretching = np.pi * np.sqrt(YOUNG_MODULUS_PA / DENSITY_KG_PER_M3) / slack_length
    clearing = 2000 * int(np.ceil(7 / (stretching * time_step) / 2000))
    print(f"time step {time_step:.3g} s, drag {damping:.4g} per s, ", end="")
    print(f"first {2 * stretching:.4g} per s for {clearing} steps")
    path = rounded_path(middle_c_path_vertices(), BEND_LENGTH_M, 1e-4)
    middles = x[mesh.elements[::12, 13]]
    speaking = (middles > 0.01) & (middles < 0.64)
    stiffness = YOUNG_MODULUS_PA * area

    state = (displacements, jnp.zeros_like(displacements))
    began, total, tolerance, fresh = time.perf_counter(), 0, ROUGH_N, True
    while total < max_steps:
        if fresh:  # clear fast stretching waves first (docstring)
            state, steps, _ = settle(
                state, model, contact, time_step, 2 * stretching, 0.0, clearing
            )
            total, fresh = total + steps, False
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
            state = (state[0] + jnp.asarray(tuning_turn(mesh, *path, pull)), state[1])
            tolerance, fresh = ROUGH_N, True
        elif worst < tolerance:
            tolerance = TOLERANCE_N
    print(f"saved {OUTPUT}")


if __name__ == "__main__":
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    string_middle_c(int(sys.argv[1]), sys.argv[2:] == ["resume"])
