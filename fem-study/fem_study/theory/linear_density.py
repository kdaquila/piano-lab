def linear_density(density_kg_per_m3: float, cross_section_area_m2: float) -> float:
    """The mass per metre μ of a wire, in kilograms per metre.

    μ = ρ A: the material's density times the wire's cross-section area
    (theory/cross_section_area.py).
    """
    return density_kg_per_m3 * cross_section_area_m2
