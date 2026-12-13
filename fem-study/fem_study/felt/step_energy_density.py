import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.axis_compressions import axis_compressions
from fem_study.felt.axis_shears import axis_shears
from fem_study.felt.squeeze_energy import squeeze_energy
from fem_study.felt.stretch_tensor import stretch_tensor
from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def step_energy_density(
    strains: Float[Array, "*points 3 3"],
    axes: Float[Array, "*points 3 3"],
    carried_pa: Float[Array, "*points 3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, "*points"]:
    """The felt's energy-like potential per unit of slack volume for one time step, in J/m³.

    Within one step the felt acts as an elastic material whose potential is
        Π = a·ψ(U) - B : E + Σᵢ ½·E_t·max(λᵢ - 1, 0)² + 2G·(E'₀₁² + E'₀₂² + E'₁₂²)
            + ½·E₀·|U - I|².
    Squeezing: ψ is Stulov's law summed over the principal stretches, the eigenvalues of
    U = √(I + 2E) (squeeze_energy.py), and B the carried stress (carried_stresses.py), so
    -∂Π/∂E = a·S(E) + B is the hereditary update's stress (step_fraction.py), S being the
    squeeze stress paired with E (squeeze_pk2_stress.py). B is held fixed in the step and
    paired with E, as Simo (1987) does, so it acts like a real stress held fixed: paired
    with U it would also feel the rotation taken out of F and soften shear. Measured
    along principal directions, a squeeze can't be relieved by shearing, which keeps the
    felt from buckling; measured along fixed felt axes it could, once squeezed harder
    than G. Stretching and shear stay rate-free springs on the felt's axes (λᵢ along
    axis i, E' the strain in those axes). E₀ is a small spring on every principal stretch
    both ways, ½·E₀·Σₖ(μₖ - 1)²: without it a direction at μ = 1 has no stiffness at all
    on its squeezed side, and next to a squeezed direction the felt can then wander (it
    loses strong ellipticity). Each principal direction squeezes on its own:
    Poisson's ratio is 0. The forces are -∂Π/∂u and the stiffness its Hessian.
    Sources: Ortiz and Stainier, CMAME 171 (1999), for the step potential idea; Simo,
    CMAME 60 (1987), for the remembered stress paired with E;
    Storåkers, J. Mech. Phys. Solids 34 (1986), for squeezing summed over principal
    stretches (his foam law with Poisson's ratio 0).
    """
    eye = jnp.eye(3, dtype=strains.dtype)
    stretches = stretch_tensor(eye + 2 * strains)
    squeezing = fraction * squeeze_energy(stretches, law) - jnp.sum(
        carried_pa * strains, axis=(-2, -1)
    )
    stretched = jnp.maximum(-axis_compressions(strains, axes), 0.0)
    tension = 0.5 * law.tension_modulus_pa * jnp.sum(stretched**2, axis=-1)
    shear = 2 * law.shear_modulus_pa * jnp.sum(axis_shears(strains, axes) ** 2, axis=-1)
    base = 0.5 * law.base_modulus_pa * jnp.sum((stretches - eye) ** 2, axis=(-2, -1))
    return squeezing + tension + shear + base
