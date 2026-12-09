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

# The bends the supports put in the strung wire, in degrees. Downbearing: about 1° at the
# bridge (0.5–1.5° across the scale); side bearing: about 7–10° at each bridge pin; both
# from construction texts and technicians (docs/fem-study-plan.md, "Support geometry").
# The agraffe's bend toward the tuning pin is a placeholder.
DOWNBEARING_DEG: float = 1.0
SIDE_BEARING_DEG: float = 8.0
AGRAFFE_BEND_DEG: float = 2.0

# Bridge pin diameter: 1.85–2.15 mm in pin size tables.
BRIDGE_PIN_DIAMETER_M: float = 2.0e-3

# The agraffe's hole and the rounding of its edges; placeholders.
AGRAFFE_HOLE_DIAMETER_M: float = 1.2e-3
AGRAFFE_EDGE_RADIUS_M: float = 0.3e-3

# The rounding of the bridge top's back edge, where the wire bends down toward the hitch
# pin, and how far the bridge top reaches toward the agraffe past the front pin;
# placeholders.
BRIDGE_EDGE_RADIUS_M: float = 1.0e-3
BRIDGE_FRONT_OVERHANG_M: float = 3.0e-3
