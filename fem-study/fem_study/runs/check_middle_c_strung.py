from pathlib import Path

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.io.write_supports_vtu import write_supports_vtu
from fem_study.io.write_vtu import write_vtu
from fem_study.mesh.middle_c_wire_mesh import middle_c_wire_mesh
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.axial_stresses import axial_stresses
from fem_study.stepping.solid_forces import solid_forces
from fem_study.stringing.middle_c_strung_start import middle_c_strung_start
from fem_study.stringing.run_directions import run_directions
from fem_study.stringing.speaking_tension import speaking_tension
from fem_study.stringing.support_reactions import support_reactions

# The four straight runs, as slack x ranges in metres: tuning pin to agraffe, the speaking
# length, between the bridge pins, back pin to hitch pin. Each keeps clear of the bends.
RUNS_M: np.ndarray = np.array([[-0.045, -0.012], [0.01, 0.64], [0.6595, 0.6605], [0.68, 0.765]])

# Where the stringing run saved the wire, and where the ParaView files go, under fem-study/.
STRUNG: Path = Path("results/stringing/middle_c_strung.npz")
FOLDER: Path = Path("results/stringing")


def check_middle_c_strung() -> None:
    """Check the strung wire against simple statics, and save it for ParaView.

    A frictionless wire carries one tension T all along, and where it turns from direction
    d_in to d_out it presses on the support there with T·(d_out - d_in), of size
    2T·sin(θ/2). The two held ends are pulled with T along the wire. The bridge's back pin
    and the bridge top share one bend (side bearing and downbearing together): the pin,
    upright, takes its sideways part, the bridge top its vertical part. Prints each
    comparison; writes the strung wire, coloured by stress along it, and the supports.
    Run from fem-study/: uv run python -m fem_study.runs.check_middle_c_strung
    """
    jax.config.update("jax_enable_x64", True)
    mesh = middle_c_wire_mesh()
    _, model, contact = middle_c_strung_start(mesh, np.float64)
    u = np.load(STRUNG)["displacements_m"]
    uj = jnp.asarray(u)

    tension = speaking_tension(uj, mesh, model)
    middles = mesh.nodes_m[mesh.elements[::12, 13], 0]
    print("tension in each run, N (mean, spread):")
    for name, (low, high) in zip(("tuning", "speaking", "pins", "hitch"), RUNS_M, strict=True):
        part = tension[(middles >= low) & (middles <= high)]
        print(f"  {name:>9}: {part.mean():8.2f}  {np.ptp(part):6.3f}")
    t = float(tension[(middles >= RUNS_M[1, 0]) & (middles <= RUNS_M[1, 1])].mean())

    d = run_directions(mesh, u, RUNS_M)
    names = ("agraffe", "front pin", "back pin + bridge")
    expected = np.array([t * (d[k + 1] - d[k]) for k in range(3)])
    print("bends, degrees:")
    for k, name in enumerate(names):
        angle = np.degrees(np.arccos(np.clip(d[k] @ d[k + 1], -1, 1)))
        print(f"  {name:>17}: {angle:.3f}")

    reactions = np.asarray(support_reactions(uj, contact))
    measured = np.array([reactions[0], reactions[2], reactions[3] + reactions[1]])
    print("support forces, N (x, y, z): measured | statics T·(d_out - d_in)")
    for name, got, want in zip(names, measured, expected, strict=True):
        print(f"  {name:>17}: {np.round(got, 2)} | {np.round(want, 2)}")
    print(f"  back pin alone {np.round(reactions[3], 2)}, bridge top {np.round(reactions[1], 2)}")

    steel = np.asarray(solid_forces(uj, model))
    x = mesh.nodes_m[:, 0]
    pulls = []
    for name, end, direction in (("tuning", x.min(), -d[0]), ("hitch", x.max(), d[3])):
        pulls.append(-steel[np.isclose(x, end)].sum(axis=0))
        print(
            f"  {name} end held with {np.round(pulls[-1], 2)} N"
            f" | statics {np.round(t * direction, 2)}"
        )
    balance = pulls[0] + pulls[1] - reactions.sum(axis=0)
    print(f"  all outside forces on the wire add to {np.round(balance, 4)} N")

    stress = np.asarray(
        axial_stresses(uj, model.geometry, model.lame_lambda_pa, model.shear_modulus_pa)
    )
    strung = WireMesh(nodes_m=mesh.nodes_m + u, elements=mesh.elements)
    fields = {"stress_mpa": stress.mean(axis=1) / 1e6, "stress_max_mpa": stress.max(axis=1) / 1e6}
    write_vtu(FOLDER / "middle_c_strung.vtu", strung, fields)
    write_supports_vtu(FOLDER / "middle_c_supports.vtu", contact.supports)
    print(f"wrote {FOLDER / 'middle_c_strung.vtu'} and {FOLDER / 'middle_c_supports.vtu'}")


if __name__ == "__main__":
    check_middle_c_strung()
