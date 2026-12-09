def prestrain(tension_n: float, young_modulus_pa: float, cross_section_area_m2: float) -> float:
    """How much tuning stretches the wire, as a fraction of its slack length (no unit).

    ε0 = T / (E A): Hooke's law for the whole wire. Middle C: 741 N / (2.02e11 Pa · 7.95e-7 m²)
    ≈ 0.46%. The mesh is the slack wire, so its lengths are the strung ones divided by 1 + ε0;
    stringing then stretches it back. Exact to first order in ε0, which is plenty at 0.46%:
    the stringing step finds the slack length that gives the tension exactly.
    """
    return tension_n / (young_modulus_pa * cross_section_area_m2)
