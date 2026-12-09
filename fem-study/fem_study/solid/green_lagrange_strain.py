from beartype import beartype
from jaxtyping import Array, Float, jaxtyped


@jaxtyped(typechecker=beartype)
def green_lagrange_strain(
    displacement_gradients: Float[Array, "*points 3 3"],
) -> Float[Array, "*points 3 3"]:
    """The Green–Lagrange strain E at each point: stretch, blind to rotation (no unit).

    E = ½ (FᵀF - I) with F = I + H, written out as E = ½ (H + Hᵀ + HᵀH). Turning a bit of
    steel without stretching it gives E = 0 exactly however far it turns: that's what lets
    a vibrating wire swing without the model mistaking its swing for strain. For small
    motions E is the familiar strain ½(H + Hᵀ). Writing it from H avoids subtracting
    numbers near 1, which in 32-bit would wipe out a vibration's strain of ~1e-7.
    Source: Bonet and Wood (2008), equation 3.15.
    """
    h = displacement_gradients
    h_t = h.swapaxes(-1, -2)
    return 0.5 * (h + h_t + h_t @ h)
