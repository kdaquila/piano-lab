import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.felt.hemisphere_directions import hemisphere_directions


@jaxtyped(typechecker=beartype)
def weakest_wave_stiffness(
    moduli: Float[np.ndarray, "3 3 3 3"],
) -> tuple[float, Float[np.ndarray, "3"]]:
    """The smallest stiffness any wave meets in the felt at one point, in pascals, and its front.

    A wave with front normal n and motion a meets the stiffness aᵀ·Q(n)·a, with Q the
    acoustic tensor Qᵢₖ = Aᵢⱼₖₗ·nⱼ·nₗ (felt_moduli.py). The felt is strongly elliptic,
    so it can't buckle at the scale of a point and its meshes converge, only if every Q(n)
    is positive definite: this returns min over n of Q(n)'s smallest eigenvalue, which
    must be positive. Searched on 4000 directions over half the sphere, then refined
    around the worst one on rings of shrinking radius.
    Sources: Knowles and Sternberg, Arch. Ration. Mech. Anal. 63 (1977), for ellipticity;
    Bonet and Wood (2008), for the acoustic tensor.
    """
    normals = hemisphere_directions(4000)
    lowest = np.linalg.eigvalsh(np.einsum("iJkL,nJ,nL->nik", moduli, normals, normals))[:, 0]
    best = normals[int(np.argmin(lowest))]
    value = float(lowest.min())
    for radius in (0.05, 0.02, 0.008, 0.003, 0.001, 0.0003):
        side = np.cross(best, [1.0, 0.0, 0.0] if abs(best[0]) < 0.9 else [0.0, 1.0, 0.0])
        side /= np.linalg.norm(side)
        other = np.cross(best, side)
        turns = np.linspace(0, 2 * np.pi, 24, endpoint=False)
        ring = best + radius * (np.outer(np.cos(turns), side) + np.outer(np.sin(turns), other))
        ring /= np.linalg.norm(ring, axis=1, keepdims=True)
        values = np.linalg.eigvalsh(np.einsum("iJkL,nJ,nL->nik", moduli, ring, ring))[:, 0]
        if values.min() < value:
            value = float(values.min())
            best = ring[int(np.argmin(values))]
    return value, best
