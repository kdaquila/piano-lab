import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def instant_stresses(
    compressions: Float[Array, "*points 3"], law: FeltLaw
) -> Float[Array, "*points 3"]:
    """The compressive stress each felt axis would carry if squeezed instantly, in pascals.

    q = E_d·cᵖ for compression c > 0 and 0 when stretched: the stress before any of it
    relaxes. It's a nominal stress, force per unslack area, as Stulov measures it.
    Source: Kartofelev and Stulov, Acta Mech. 225 (2014), eq. (11).
    """
    return law.instant_modulus_pa * jnp.maximum(compressions, 0.0) ** law.exponent
