import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.mesh.target_element_length import target_element_length


@jaxtyped(typechecker=beartype)
def graded_boundaries(
    start_m: float,
    end_m: float,
    fine_zones_m: tuple[tuple[float, float], ...],
    fine_length_m: float,
    coarse_length_m: float,
    growth_ratio: float,
) -> Float[np.ndarray, " boundaries"]:
    """Where the elements start and end along the wire, from start_m to end_m, in metres.

    Steps along the wire, each element as long as target_element_length asks for at its
    midpoint, until the end is reached. The midpoint depends on the length being chosen, so
    the length is found by repeating h = target(x + h/2) a few times; the target changes
    slowly with position, so it settles almost at once. The last step rarely lands exactly
    on the end, so all the positions are then stretched or squeezed together by the same
    small factor (well under 1%) to make it land, choosing whichever element count needs
    the smaller factor.
    """
    positions = [start_m]
    while positions[-1] < end_m:
        x = positions[-1]
        h = fine_length_m
        for _ in range(8):
            h = target_element_length(
                x + h / 2, fine_zones_m, fine_length_m, coarse_length_m, growth_ratio
            )
        positions.append(x + h)
    span = end_m - start_m
    over = (positions[-1] - start_m) / span
    under = (positions[-2] - start_m) / span
    if len(positions) > 2 and abs(under - 1) < abs(over - 1):
        positions.pop()
    marched = np.array(positions)
    return start_m + (marched - start_m) * span / (marched[-1] - start_m)
