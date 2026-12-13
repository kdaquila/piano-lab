import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.felt.carried_stresses import carried_stresses
from fem_study.felt.felt_point_stretches import felt_point_stretches
from fem_study.felt.squeeze_pk2_stress import squeeze_pk2_stress
from fem_study.felt.step_fraction import step_fraction
from fem_study.felt.updated_memory import updated_memory
from fem_study.hammer.drop_displacements import drop_displacements
from fem_study.hammer.drop_step import drop_step
from fem_study.hammer.face_force import face_force
from fem_study.hammer.types.drop_model import DropModel


@jaxtyped(typechecker=beartype)
def felt_drop(
    model: DropModel, velocity_m_per_s: float, time_step_s: float, face_height_m: float
) -> tuple[Float[np.ndarray, " steps"], Float[np.ndarray, " steps"], Float[np.ndarray, " steps"]]:
    """The meshed hammer striking a rigid face: times (s), head travels (m), forces (N).

    The hammer starts unstrained in free flight at Vₕ, its crown just touching the face,
    and is stepped by Newmark's average-acceleration method (as stepping/newmark_step.py).
    Each step minimises its potential by Newton's method with a line search (drop_step.py).
    The felt's memory starts at zero, is carried into each step's potential and updated
    once the step converges (felt/updated_memory.py). The force is
    the whole hammer's, 4× the quarter's. Runs until the felt has let go of the face and
    the head is moving away.
    """
    law, dt = model.law, time_step_s
    fraction = step_fraction(law, dt)
    size = model.masses_kg.shape[0]
    masses = np.asarray(model.masses_kg)
    face = face_height_m
    z_slots = np.unique(np.asarray(model.slots)[:, 2])
    q, a, v = np.zeros(size), np.zeros(size), np.zeros(size)
    v[z_slots[z_slots < size]] = velocity_m_per_s
    u = drop_displacements(jnp.asarray(q), model)
    instant = squeeze_pk2_stress(felt_point_stretches(u, model.geometry), law)
    memory = jnp.zeros_like(instant)
    times, travels, forces = [0.0], [0.0], [0.0]
    touched = False
    while len(times) < 100_000:
        carried = carried_stresses(memory, instant, law, dt)
        predicted = q + dt * v
        target = predicted + 0.25 * dt**2 * a
        guess = drop_step(target, masses, model, carried, fraction, face, dt, 1e-7)
        if guess is None:
            raise RuntimeError(f"a drop step didn't converge at {times[-1] * 1e3:.3f} ms")
        next_a = 4 / dt**2 * (guess - predicted) - a
        v = v + 0.5 * dt * (a + next_a)
        q, a = guess, next_a
        u = drop_displacements(jnp.asarray(q), model)
        after = squeeze_pk2_stress(felt_point_stretches(u, model.geometry), law)
        memory = updated_memory(memory, instant, after, law, dt)
        instant = after
        force = 4 * face_force(jnp.asarray(q), model, face)
        times.append(times[-1] + dt)
        travels.append(float(q[-1]))
        forces.append(force)
        touched = touched or force > 0
        if touched and force == 0.0 and v[-1] < 0:
            break
    return np.array(times), np.array(travels), np.array(forces)
