import numpy as np
from beartype import beartype
from jaxtyping import Bool, Float, Int, jaxtyped


@jaxtyped(typechecker=beartype)
def add_to_band(
    band: Float[np.ndarray, "band unknowns"],
    free: Bool[np.ndarray, " unknowns"],
    rows: Int[np.ndarray, " entries"],
    cols: Int[np.ndarray, " entries"],
    values: Float[np.ndarray, " entries"],
) -> None:
    """Add matrix entries K[row, col] += value into a symmetric matrix's stored upper band.

    LAPACK's upper band layout (statics/banded_stiffness.py): K[i, j] with i <= j lives at
    band[b + i - j, j]. Entries below the diagonal are skipped (the band holds each pair
    once), and so are any touching a held unknown. Repeated positions add up. In place.
    """
    half = band.shape[0] - 1
    keep = (rows <= cols) & free[rows] & free[cols]
    np.add.at(band, (half + rows[keep] - cols[keep], cols[keep]), values[keep])
