import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jax.jit
@jaxtyped(typechecker=beartype)
def downhill_stiffnesses(
    stiffnesses: Float[Array, "elements 81 81"],
) -> Float[Array, "elements 81 81"]:
    """Each element's stiffness with its negative curvatures set to zero, in N/m.

    K = V·diag(w)·Vᵀ becomes V·diag(max(w, 0))·Vᵀ. The sum of such matrices plus the
    step's inertia is positive definite, so a Newton update solved with it always points
    downhill on the step's potential, even from a guess where the felt is squeezed so far
    that it could buckle. It changes only Newton's path, never the answer it converges to
    (where the potential's gradient is zero). Used when the exact stiffness's update
    doesn't point downhill (drop_step.py).
    Source: Teran, Sifakis, Irving and Fedkiw, "Robust quasistatic finite elements and
    flesh simulation", SCA 2005 (their definiteness fix).
    """
    curvatures, modes = jnp.linalg.eigh(stiffnesses)
    kept = jnp.maximum(curvatures, 0.0)
    return jnp.einsum("eik,ek,ejk->eij", modes, kept, modes)
