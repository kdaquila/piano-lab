import jax.numpy as jnp
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.solid.displacement_gradients import displacement_gradients
from fem_study.solid.green_lagrange_strain import green_lagrange_strain
from fem_study.solid.types.reference_geometry import ReferenceGeometry


@jaxtyped(typechecker=beartype)
def axial_stresses(
    displacements_m: Float[Array, "nodes 3"],
    geometry: ReferenceGeometry,
    lame_lambda_pa: float,
    shear_modulus_pa: float,
) -> Float[Array, "elements points"]:
    """The true stress along the wire at every Gauss point, in pascals; positive is pulling.

    The Cauchy stress σ = F·S·Fᵀ / det F (force per area of the strung, thinned wire), along
    the wire's direction there, t = F·e_x / |F·e_x|: σ_tt = tᵀ·σ·t. Tension spreads it evenly
    over the cross-section (741 N / 0.795 mm² ≈ 0.93 GPa); bending adds to one side and
    takes from the other.
    Source: Bonet and Wood (2008), equations 5.21 and 6.21.
    """
    h = displacement_gradients(displacements_m, geometry)
    e = green_lagrange_strain(h)
    eye = jnp.eye(3, dtype=h.dtype)
    f = eye + h
    trace = jnp.trace(e, axis1=-2, axis2=-1)[..., None, None]
    s = lame_lambda_pa * trace * eye + 2 * shear_modulus_pa * e
    sigma = f @ s @ f.swapaxes(-1, -2) / jnp.linalg.det(f)[..., None, None]
    t = f[..., :, 0] / jnp.linalg.norm(f[..., :, 0], axis=-1, keepdims=True)
    return jnp.einsum("...i,...ij,...j->...", t, sigma, t)
