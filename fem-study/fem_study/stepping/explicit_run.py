from functools import partial

import jax
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.stepping.explicit_step import State, explicit_step
from fem_study.stepping.types.solid_model import SolidModel


@partial(jax.jit, static_argnames=("time_step_s", "steps"))
@jaxtyped(typechecker=beartype)
def explicit_run(state: State, model: SolidModel, time_step_s: float, steps: int) -> State:
    """`steps` explicit steps in a row, compiled into one loop, returning the final state.

    jax.lax.scan repeats explicit_step without returning to Python in between, which is
    what makes long runs fast. Changing the step or the count recompiles (a few seconds).
    """
    final, _ = jax.lax.scan(
        lambda s, _: (explicit_step(s, model, time_step_s), None), state, length=steps
    )
    return final
