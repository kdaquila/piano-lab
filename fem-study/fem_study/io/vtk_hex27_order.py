# VTK's node order for a 27-node brick (its "triquadratic hexahedron", cell type 29): entry i
# is the lattice index a + 3b + 9c (types/wire_mesh.py) of VTK's node i. VTK numbers the
# 8 corners first, then the 12 edge midpoints, the 6 face centres and the centre.
# Source: VTK 9.7.2, vtkTriQuadraticHexahedron.GetParametricCoords(), printed 2026-12-09.
VTK_HEX27_ORDER: tuple[int, ...] = (
    0, 2, 8, 6, 18, 20, 26, 24,  # corners
    1, 5, 7, 3, 19, 23, 25, 21, 9, 11, 17, 15,  # edge midpoints
    12, 14, 10, 16, 4, 22,  # face centres: -ξ, +ξ, -η, +η, -ζ, +ζ
    13,  # centre
)  # fmt: skip
