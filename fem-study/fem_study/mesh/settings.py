# How finely the wire is meshed. First guesses, to be settled by convergence tests: the mesh
# is refined until the modes and the forces at the supports stop changing.

# Element length along the wire where it touches a support, in metres: contact needs the
# wire's surface resolved there, so about the size of a cross-section element.
FINE_ELEMENT_LENGTH_M: float = 0.2e-3

# Element length along the wire away from the supports, in metres. Axial waves alone would
# allow about 5 mm; 1.5 mm keeps the elements from getting too long and thin.
COARSE_ELEMENT_LENGTH_M: float = 1.5e-3

# How much longer each element may be than its neighbour: 15%. Gradual growth keeps waves
# from reflecting off sudden changes in element size.
GROWTH_RATIO: float = 1.15

# How far the fine elements reach past each support, in metres.
FINE_ZONE_MARGIN_M: float = 2e-3

# The O-grid's inner square: its half-width as a fraction of the wire's radius. With 0.4 the
# square's elements and the ring's are about the same size.
INNER_SQUARE_FRACTION: float = 0.4
