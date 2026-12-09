def lame_lambda(young_modulus_pa: float, shear_modulus_pa: float) -> float:
    """Lamé's first parameter λ of an isotropic material, in pascals.

    λ = G (E - 2G) / (3G - E). Together with the shear modulus G (Lamé's μ) it sets how the
    material resists a change of volume. Piano wire (materials/piano_wire.py): about
    8.84e10 Pa, which corresponds to a Poisson's ratio ν = E/(2G) - 1 ≈ 0.26.
    Source: Sadd, "Elasticity: Theory, Applications, and Numerics", 4th ed. (2020), table 4.1.
    """
    g = shear_modulus_pa
    return g * (young_modulus_pa - 2 * g) / (3 * g - young_modulus_pa)
