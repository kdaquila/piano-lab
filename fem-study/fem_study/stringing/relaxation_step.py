from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.out_of_balance import out_of_balance
from fem_study.stringing.types.contact_model import ContactModel

Relaxing = tuple[Float[Array, "nodes 3"], Float[Array, "nodes 3"]]


@jaxtyped(typechecker=beartype)
def relaxation_step(
    state: Relaxing,
    model: SolidModel,
    contact: ContactModel,
    time_step_s: float,
    damping_per_s: float,
) -> Relaxing:
    """One step of settling the wire: move as the forces push, against a heavy drag.

    "Dynamic relaxation": the wire moves as in a real time step, with a drag force -c·m·v
    on every node, until it comes to rest where the forces balance. The path there isn't
    physical, which is fine: only the resting shape is wanted. The drag is applied
    centrally, v ← ((1 - cΔt/2)·v + Δt·f/m) / (1 + cΔt/2). state is (displacements,
    velocities).
    Choosing c: a mode of frequency ω decays at rate c/2 if ω > c/2, and ω²/c if slower;
    c = 2ω_slow damps the slowest mode that needs to move critically, and every faster one
    decays at least as fast (the caller picks ω_slow: runs/string_middle_c.py).
    Kinetic damping (zeroing all velocities at each kinetic-energy peak) was tried first
    and stalled: the fast vibrations inside the wire set the peaks, so the slow sliding of
    the wire around its supports kept restarting from rest.
    Source: Underwood, "Dynamic relaxation", in Belytschko and Hughes (eds.),
    "Computational Methods for Transient Analysis" (1983), chapter 5.
    """
    displacements, velocities = state
    masses = model.masses_kg[:, None]
    force = out_of_balance(displacements, model, contact)
    half = 0.5 * damping_per_s * time_step_s
    velocities = ((1 - half) * velocities + time_step_s * force / masses) / (1 + half)
    return displacements + time_step_s * velocities, velocities
