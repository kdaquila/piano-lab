from functools import partial

import jax
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.felt.deformation_energy_density import deformation_energy_density
from fem_study.felt.types.felt_law import FeltLaw


@partial(jax.jit, static_argnames=("law", "fraction"))
@jaxtyped(typechecker=beartype)
def felt_moduli(
    deformation: Float[Array, "3 3"],
    axes: Float[Array, "3 3"],
    carried_pa: Float[Array, "3 3"],
    law: FeltLaw,
    fraction: float,
) -> Float[Array, "3 3 3 3"]:
    """The felt's tangent moduli Aᵢⱼₖₗ = ∂²Π/∂Fᵢⱼ∂Fₖₗ at one point, in pascals.

    Π is the step potential density written in the deformation gradient F
    (deformation_energy_density.py). A holds both the material's stiffness and the
    geometric stiffness of the stress it already carries; whether waves can travel through
    the felt in every direction is read off it (weakest_wave_stiffness.py).
    Source: Bonet and Wood (2008), section 6.6, for tangent moduli in F.
    """
    flat = jax.hessian(deformation_energy_density)(
        deformation.ravel(), axes, carried_pa, law, fraction
    )
    return flat.reshape(3, 3, 3, 3)
