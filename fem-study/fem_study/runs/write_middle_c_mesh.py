from pathlib import Path

import numpy as np

from fem_study.elements.element_lengths import element_lengths
from fem_study.elements.jacobian_ratio import jacobian_ratio
from fem_study.elements.mesh_volume import mesh_volume
from fem_study.io.write_vtu import write_vtu
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh


def write_middle_c_mesh(path: Path) -> None:
    """Build middle C's wire mesh, save it for ParaView, and print a short summary.

    Each element carries two fields to colour by: its length along the wire in millimetres,
    and its shape quality (elements/jacobian_ratio.py). Run from fem-study/:
    uv run python -m fem_study.runs.write_middle_c_mesh
    """
    mesh = middle_c_wire_mesh()
    lengths_mm = 1e3 * element_lengths(mesh)
    quality = jacobian_ratio(mesh)
    write_vtu(path, mesh, {"element_length_mm": lengths_mm, "jacobian_ratio": quality})

    x = mesh.nodes_m[:, 0]
    radius_m = float(np.max(np.hypot(mesh.nodes_m[:, 1], mesh.nodes_m[:, 2])))
    cylinder_m3 = np.pi * radius_m**2 * float(x.max() - x.min())
    print(f"wrote {path}")
    slices = len(mesh.elements) // 12
    print(f"{len(mesh.nodes_m):,} nodes, {len(mesh.elements):,} elements, {slices} slices")
    print(f"wire from x = {1e3 * x.min():.2f} mm to {1e3 * x.max():.2f} mm (slack)")
    print(f"element length {lengths_mm.min():.3f} to {lengths_mm.max():.3f} mm")
    print(f"shape quality {quality.min():.3f} to {quality.max():.3f}")
    print(f"volume {mesh_volume(mesh) / cylinder_m3 - 1:+.2e} relative to a true cylinder")


if __name__ == "__main__":
    write_middle_c_mesh(Path("results/mesh/middle_c_wire.vtu"))
