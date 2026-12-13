from functools import partial

import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.squeeze_stress_tangent import squeeze_stress_tangent
from fem_study.felt.types.felt_law import FeltLaw


@partial(jax.custom_jvp, nondiff_argnums=(1,))
@jaxtyped(typechecker=beartype)
def squeeze_stress(
    stretches: Float[Array, "*points 3 3"], law: FeltLaw
) -> Float[Array, "*points 3 3"]:
    """The stress the felt would carry if squeezed instantly to stretch U, in pascals.

    T = Σₖ E_d·max(1 - μₖ, 0)ᵖ·nₖnₖᵀ, with μₖ and nₖ the principal stretches and their
    directions (U's eigenvalues and eigenvectors): Stulov's instant stress E_d·cᵖ along
    each direction the felt is squeezed, with c = 1 - μ, and none along stretched ones.
    It is the slope -∂ψ/∂U of the squeeze energy (squeeze_energy.py); the felt remembers
    T/μ instead (squeeze_pk2_stress.py). Its derivative is squeeze_stress_tangent.py.
    Sources: Kartofelev and Stulov, Acta Mech. 225 (2014), eq. (11); Storåkers,
    J. Mech. Phys. Solids 34 (1986), for laws summed over principal stretches.
    """
    principal, directions = jnp.linalg.eigh(stretches)
    values = law.instant_modulus_pa * jnp.maximum(1 - principal, 0.0) ** law.exponent
    return jnp.einsum("...ik,...k,...jk->...ij", directions, values, directions)


squeeze_stress.defjvp(
    lambda law, primals, tangents: (
        squeeze_stress(primals[0], law),
        squeeze_stress_tangent(primals[0], tangents[0], law),
    )
)
