import math

import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.hammer.types.stulov_hammer import StulovHammer


@jaxtyped(typechecker=beartype)
def stulov_hammer_drop(
    hammer: StulovHammer, velocity_m_per_s: float, time_step_s: float
) -> tuple[Float[np.ndarray, " steps"], Float[np.ndarray, " steps"], Float[np.ndarray, " steps"]]:
    """Stulov's hammer striking a rigid face: times (s), compressions (m) and forces (N).

    m₀·ü = -F(u), u(0) = 0, u̇(0) = Vₕ (Stulov 2005, eqs. 7–8), with F his hereditary law
    (types/stulov_hammer.py), stepped by velocity Verlet. The memory follows the same exact
    update as the felt law's (felt/updated_memory.py), so F = (1 - ε)·F₀·uᵖ + H. Runs until
    the felt lets go (the force falls to zero while the hammer moves away).
    """
    tau, eps = hammer.relaxation_time_s, hammer.hereditary_amplitude
    decay, half = math.exp(-time_step_s / tau), math.exp(-time_step_s / (2 * tau))
    u, v, memory, instant = 0.0, velocity_m_per_s, 0.0, 0.0
    force = 0.0
    times, compressions, forces = [0.0], [0.0], [0.0]
    while len(times) < 10_000_000:
        u_next = u + v * time_step_s - 0.5 * force / hammer.mass_kg * time_step_s**2
        instant_next = hammer.stiffness_n_per_mm_p * max(u_next * 1e3, 0.0) ** hammer.exponent
        memory = decay * memory + eps * half * (instant_next - instant)
        force_next = max((1 - eps) * instant_next + memory, 0.0) if u_next > 0 else 0.0
        v -= 0.5 * (force + force_next) / hammer.mass_kg * time_step_s
        u, instant, force = u_next, instant_next, force_next
        times.append(times[-1] + time_step_s)
        compressions.append(u)
        forces.append(force)
        if force == 0.0 and v < 0:
            break
    return np.array(times), np.array(compressions), np.array(forces)
