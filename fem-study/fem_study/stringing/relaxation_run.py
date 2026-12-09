from functools import partial

import jax
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.relaxation_step import Relaxing, relaxation_step
from fem_study.stringing.types.contact_model import ContactModel


@partial(jax.jit, static_argnames=("time_step_s", "damping_per_s", "steps"))
@jaxtyped(typechecker=beartype)
def relaxation_run(
    state: Relaxing,
    model: SolidModel,
    contact: ContactModel,
    time_step_s: float,
    damping_per_s: float,
    steps: int,
) -> Relaxing:
    """`steps` settling steps in a row, compiled into one loop (relaxation_step.py)."""
    final, _ = jax.lax.scan(
        lambda s, _: (relaxation_step(s, model, contact, time_step_s, damping_per_s), None),
        state,
        length=steps,
    )
    return final
