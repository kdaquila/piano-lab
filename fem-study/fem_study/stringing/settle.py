import time

import jax.numpy as jnp
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.out_of_balance import out_of_balance
from fem_study.stringing.relaxation_run import relaxation_run
from fem_study.stringing.relaxation_step import Relaxing
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def settle(
    state: Relaxing,
    model: SolidModel,
    contact: ContactModel,
    time_step_s: float,
    damping_per_s: float,
    tolerance_n: float,
    max_steps: int,
    chunk: int = 2000,
) -> tuple[Relaxing, int, float]:
    """Settle the wire on its supports until no node is pushed by more than tolerance_n.

    Runs relaxation_run in chunks, printing the largest out-of-balance force and the
    elapsed time after each, and stops when it falls under tolerance_n newtons or after
    max_steps. Returns the state, the steps taken and the final largest force.
    """
    began = time.perf_counter()
    steps, worst = 0, float("inf")
    while steps < max_steps:
        state = relaxation_run(state, model, contact, time_step_s, damping_per_s, chunk)
        steps += chunk
        worst = float(jnp.max(jnp.abs(out_of_balance(state[0], model, contact))))
        took = time.perf_counter() - began
        print(f"  {steps:>7} steps: largest out-of-balance {worst:.2e} N, {took:.0f} s")
        if worst < tolerance_n:
            break
    return state, steps, worst
