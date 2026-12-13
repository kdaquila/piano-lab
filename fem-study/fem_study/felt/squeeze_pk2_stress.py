import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def squeeze_pk2_stress(
    stretches: Float[Array, "*points 3 3"], law: FeltLaw
) -> Float[Array, "*points 3 3"]:
    """The instant squeeze stress paired with the strain E, S = -∂ψ/∂E, in pascals.

    S = Σₖ E_d·max(1 - μₖ, 0)ᵖ/μₖ·nₖnₖᵀ, with μₖ and nₖ the principal stretches and their
    directions (U's eigenvalues and eigenvectors). It is the squeeze stress T
    (squeeze_stress.py) divided by the stretch along each direction, because a change of
    E = ½(U² - I) along a principal direction is μ times the change of U: S : dE = T : dU,
    the same work. This second Piola–Kirchhoff stress is what the felt remembers
    (updated_memory.py): a remembered stress paired with E acts on the felt like a real
    stress held fixed, while one paired with U also feels the rotation that taking U out
    of F removes, and softens the felt under shear.
    Used only after a step converges, so it needs no derivative.
    Sources: Kartofelev and Stulov, Acta Mech. 225 (2014), eq. (11); Simo, "On a fully
    three-dimensional finite-strain viscoelastic damage model", CMAME 60 (1987).
    """
    principal, directions = jnp.linalg.eigh(stretches)
    squeeze = jnp.maximum(1 - principal, 0.0)
    values = law.instant_modulus_pa * squeeze**law.exponent / principal
    return jnp.einsum("...ik,...k,...jk->...ij", directions, values, directions)
