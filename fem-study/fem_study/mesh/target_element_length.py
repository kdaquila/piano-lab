def target_element_length(
    x_m: float,
    fine_zones_m: tuple[tuple[float, float], ...],
    fine_length_m: float,
    coarse_length_m: float,
    growth_ratio: float,
) -> float:
    """How long an element centred at position x along the wire should be, in metres.

    h(x) = min(coarse, fine + k·d), with d the distance from x to the nearest fine zone (0
    inside one) and k = 2(g - 1)/(g + 1). With each element sized at its own midpoint, that
    slope makes neighbours differ by exactly the growth ratio g, growing away from a zone
    and shrinking toward one alike: h₂ = h₁ + k·(h₁ + h₂)/2 gives h₂/h₁ = g.
    fine_zones_m lists (start, end) pairs in metres.
    """
    slope = 2 * (growth_ratio - 1) / (growth_ratio + 1)
    distance_m = min(max(start - x_m, x_m - end, 0.0) for start, end in fine_zones_m)
    return min(coarse_length_m, fine_length_m + slope * distance_m)
