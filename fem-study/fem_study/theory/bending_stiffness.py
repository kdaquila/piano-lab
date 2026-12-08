def bending_stiffness(young_modulus_pa: float, second_moment_of_area_m4: float) -> float:
    """The bending stiffness EI of a wire, in newton square metres.

    EI = E · I: the steel's stiffness times the cross-section's resistance to bending. It links
    bending moment and curvature, M = EI κ, and adds the -EI ∂⁴w/∂x⁴ term to a string's motion.
    Source: Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed. (1998), ch. 2.
    """
    return young_modulus_pa * second_moment_of_area_m4
