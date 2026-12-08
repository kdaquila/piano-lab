# Piano wire: the high-carbon steel of a plain string, as Chabassier and Duruflé model it.
# Source: J. Chabassier and M. Duruflé, "Physical parameters for piano modeling",
# INRIA technical report RT-0425 (2012), section 3.2, used for every string.

# Young's modulus E: how hard the steel resists being stretched, in pascals.
YOUNG_MODULUS_PA: float = 2.02e11

# Shear modulus G: how hard the steel resists shearing, in pascals. The beam's shear spring uses it.
SHEAR_MODULUS_PA: float = 8.0e10

# Density ρ, in kilograms per cubic metre. Same report, appendix A, every plain string.
DENSITY_KG_PER_M3: float = 7850.0
