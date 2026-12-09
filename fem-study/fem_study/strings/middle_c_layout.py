# Where middle C's wire runs beyond its speaking length, as strung, in metres.
# Coordinates: x along the wire from the agraffe's bearing point (x = 0) toward the bridge,
# y sideways, z up. The speaking length ends at the bridge's front pin, x = LENGTH_M
# (strings/middle_c.py).
#
# No source gives these for one piano's middle C. They are plausible placeholders, to be
# sensitivity-tested (docs/fem-study-plan.md, "Support geometry"); only those the sound turns
# out to depend on get a closer search.

# From the tuning pin to the agraffe's bearing point: the front back length. Placeholder.
FRONT_LENGTH_M: float = 0.050

# From the bridge's front pin to the hitch pin: the rear back length (the duplex). Placeholder.
REAR_LENGTH_M: float = 0.120

# Along the wire, from the bridge's front pin to its back pin. Placeholder.
BRIDGE_PIN_SPACING_M: float = 0.012

# The agraffe's thickness along the wire, where the wire passes through its hole. Placeholder.
AGRAFFE_THICKNESS_M: float = 0.005

# How far the agraffe reaches past its bearing point toward the bridge: the speaking length
# starts about 1.5 mm inside it. Source: technician guidance (docs/fem-study-plan.md).
AGRAFFE_OVERHANG_M: float = 1.5e-3
