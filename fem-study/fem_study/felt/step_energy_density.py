import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.axis_compressions import axis_compressions
from fem_study.felt.axis_shears import axis_shears
from fem_study.felt.types.felt_law import FeltLaw


@jaxtyped(typechecker=beartype)
def step_energy_density(
    strains: Float[Array, "*points 3 3"],
    axes: Float[Array, "*points 3 3"],
    carried_pa: Float[Array, "*points 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, "*points"]:
    """The felt's energy-like potential per unit of slack volume for one time step, in J/m³.

    Within one step the felt acts as an elastic material whose potential is, per axis,
        Π = a·E_d·c^(p+1)/(p+1) + b·c + ½·E_t·max(-c, 0)²,
    plus 2G·(E'₀₁² + E'₀₂² + E'₁₂²) for shear. Its derivative along c is the stress
    a·q(c) + b of the hereditary update (step_fraction.py, carried_stresses.py) plus the
    rate-free tension spring, so the forces are -∂Π/∂u and the stiffness its Hessian, as for
    the steel. Each axis is its own spring: Poisson's ratio is 0. For the hammer only
    squeezing is hereditary: tension and shear are elastic springs (materials/hammer_felt.py).
    Source: Ortiz and Stainier, "The variational formulation of viscoplastic constitutive
    updates", CMAME 171 (1999), for the step potential idea.
    """
    c = axis_compressions(strains, axes)
    p = law.exponent
    squeezed = jnp.maximum(c, 0.0)
    stretched = jnp.maximum(-c, 0.0)
    per_axis = (
        fraction * law.instant_modulus_pa * squeezed ** (p + 1) / (p + 1)
        + carried_pa * c
        + 0.5 * law.tension_modulus_pa * stretched**2
    )
    shear = 2 * law.shear_modulus_pa * jnp.sum(axis_shears(strains, axes) ** 2, axis=-1)
    return jnp.sum(per_axis, axis=-1) + shear
