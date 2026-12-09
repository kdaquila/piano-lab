def stable_time_step(highest_frequency_rad_per_s: float, safety: float = 0.8) -> float:
    """The largest explicit time step that won't blow up, with a safety margin, in seconds.

    Δt = safety · 2/ω_max. The central-difference method is stable for ω·Δt ≤ 2 in every
    mode, so the mesh's fastest mode sets the limit for all. The margin covers ω_max being
    measured slightly low (highest_frequency.py) and stiffening as the wire moves.
    Source: Hughes (2000), section 9.1.
    """
    return safety * 2 / highest_frequency_rad_per_s
