# Wool hammer felt, as a material: starting values for the felt law (felt/), before the
# drop-test calibration fits them to a whole middle C hammer.

# Fast-loading ("dynamic") Young's modulus E_d, in pascals: the felt's stiffness for a squeeze
# much quicker than its relaxation time. Kartofelev and Stulov, "Propagation of deformation
# waves in wool felt", Acta Mech. 225, 3103–3113 (2014), eq. (20): static modulus 0.6 MPa
# measured on hammer-felt pads, divided by 1 - γ.
INSTANT_MODULUS_PA: float = 60.0e6

# Nonlinearity exponent p: stress grows as (compression)^p. Same paper, which uses 1.5 only in
# illustrative examples; the drop test fits the real value.
EXPONENT: float = 1.5

# Hereditary amplitude γ: the fraction of the instant stress that relaxes away. The static
# modulus is (1 - γ)·E_d. Same paper, eq. (20), chosen there "for realistic results".
HEREDITARY_AMPLITUDE: float = 0.99

# Relaxation time τ₀, in seconds. Same paper, eq. (20), also chosen.
RELAXATION_TIME_S: float = 20.0e-6

# Density ρ, in kg/m³. Same paper, measured on the pads.
DENSITY_KG_PER_M3: float = 1000.0

# Young's modulus in tension, in pascals: wool felt pulled is far stiffer than felt squeezed.
# An assumption from the initial slope of a slow tensile test on wool felt (about 4.5 MPa at
# 45% strain), doi 10.1177/0040517520915836, Fig. 2a. Treated as rate-independent.
TENSION_MODULUS_PA: float = 10.0e6

# Shear modulus, in pascals. No source: an assumption, E/2 for the tension modulus, which is
# G = E / (2(1 + ν)) with the felt law's ν = 0. Tested for sensitivity, not trusted.
SHEAR_MODULUS_PA: float = 5.0e6

# Small-strain modulus E₀, in pascals, along every principal stretch both ways. Stulov's
# E_d·cᵖ starts with no stiffness, which in 3D leaves directions free to wander (the felt
# loses strong ellipticity: Knowles and Sternberg's condition (v), as stated in Voss, Ghiba,
# Martin and Neff, arXiv:2008.04188, lemma 2.3). A placeholder of the same order as the
# static modulus Kartofelev and Stulov (2014), eq. (20), measured on hammer-felt pads
# (0.6 MPa); not the same quantity, so tested for sensitivity, not trusted.
BASE_MODULUS_PA: float = 0.6e6
