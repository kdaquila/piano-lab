# Middle C's hammer head and felt, as open-grand-piano designs them (model/string_path.py at
# commit 06c6bae): a soft-maple head, half-round at its striking end, with a felt strip
# wrapped round that end in a U. The crown is a cylinder whose axis runs across the strings.

# The head's thickness along the string, in metres; its half-round end has half this radius.
HEAD_THICKNESS_M: float = 9.5e-3

# The head's width across the strings, in metres.
HEAD_WIDTH_M: float = 12.7e-3

# The felt's thickness, in metres, so the crown's radius is 4.75 + 9.5 = 14.25 mm.
FELT_THICKNESS_M: float = 9.5e-3

# The felt strip's length before it's wrapped, along its middle, in metres: round the
# half-round, then about 6.1 mm down each side of the head.
FELT_LENGTH_M: float = 42e-3

# The head and felt's mass, in kilograms: Stulov's fit across a set of Abel hammers at key 40,
# m₀ = 11.074 - 0.074·N + 0.0001·N² grams (Acta Acust. 91, 1086–1097, 2005, eq. 12).
# open-grand-piano's design weighs 8.9 g; the drop test uses Stulov's mass, since it
# calibrates against his hammer.
STULOV_MASS_KG: float = 8.27e-3

# Stulov's whole-hammer law at key 40, F = F₀·[uᵖ - (ε/τ₀)∫uᵖ·e^((ξ-t)/τ₀)dξ] with u in mm
# (same paper, eqs. 13–16): F₀ in N/mm^p, p, ε and τ₀ in seconds.
STULOV_STIFFNESS_N_PER_MM_P: float = 15500.0 * 2.718281828459045 ** (0.059 * 40)
STULOV_EXPONENT: float = 3.7 + 0.015 * 40
STULOV_HEREDITARY_AMPLITUDE: float = 0.9894 + 0.000088 * 40
STULOV_RELAXATION_TIME_S: float = (2.72 - 0.02 * 40 + 0.00009 * 40**2) * 1e-6

# The striking velocity Stulov's set was measured at for key N: Vₕ = 0.849 - 0.004·N m/s
# (same paper, eq. 11), so about 0.69 m/s at middle C.
STULOV_SET_VELOCITY_M_PER_S: float = 0.849 - 0.004 * 40
