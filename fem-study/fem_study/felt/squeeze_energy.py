from functools import partial

import jax
import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.squeeze_stress import squeeze_stress
from fem_study.felt.types.felt_law import FeltLaw


@partial(jax.custom_jvp, nondiff_argnums=(1,))
@jaxtyped(typechecker=beartype)
def squeeze_energy(stretches: Float[Array, "*points 3 3"], law: FeltLaw) -> Float[Array, "*points"]:
    """The energy per unit volume stored by squeezing the felt instantly to stretch U, in J/m³.

    ψ = Σₖ E_d·max(1 - μₖ, 0)ᵖ⁺¹/(p + 1), summed over the three principal stretches μₖ:
    Stulov's law on each direction the felt is squeezed in, whichever way those directions
    point. Shearing can't hide a squeeze from it (it only makes the smallest μ smaller),
    so unlike a squeeze measured along fixed felt axes it can't buckle.
    Its change is dψ = -T : dU, with T the squeeze stress (squeeze_stress.py).
    Sources: Kartofelev and Stulov, Acta Mech. 225 (2014), eq. (11); Storåkers,
    J. Mech. Phys. Solids 34 (1986).
    """
    principal = jnp.linalg.eigvalsh(stretches)
    squeeze = jnp.maximum(1 - principal, 0.0)
    p = law.exponent
    return jnp.sum(law.instant_modulus_pa * squeeze ** (p + 1) / (p + 1), axis=-1)


squeeze_energy.defjvp(
    lambda law, primals, tangents: (
        squeeze_energy(primals[0], law),
        -jnp.sum(squeeze_stress(primals[0], law) * tangents[0], axis=(-2, -1)),
    )
)
