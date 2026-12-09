import jax.numpy as jnp
import numpy as np

from fem_study.materials.piano_wire import DENSITY_KG_PER_M3, SHEAR_MODULUS_PA, YOUNG_MODULUS_PA
from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.solid.reference_geometry import reference_geometry
from fem_study.solid.surface_areas import surface_areas
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.middle_c_path_vertices import middle_c_path_vertices
from fem_study.stringing.middle_c_supports import middle_c_supports
from fem_study.stringing.rounded_path import rounded_path
from fem_study.stringing.strung_displacements import strung_displacements
from fem_study.stringing.types.contact_model import ContactModel
from fem_study.strings.middle_c import DIAMETER_M, TENSION_N
from fem_study.theory.cross_section_area import cross_section_area
from fem_study.theory.lame_lambda import lame_lambda
from fem_study.theory.uniaxial_stretch import uniaxial_stretch

# How far each bend of the starting guess is spread, in metres: about the distance over
# which a tensioned wire's stiffness rounds a corner, 2·√(EI/T) ≈ 7 mm for middle C
# (Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed. (1998), section 2.18).
BEND_LENGTH_M: float = 7e-3


def middle_c_strung_start(
    mesh: WireMesh, force_dtype: type = np.float32
) -> tuple[np.ndarray, SolidModel, ContactModel]:
    """Middle C's wire laid on its supports as a first guess, with its models: (u, solid, contact).

    The slack wire is laid along the bent path (stringing/middle_c_path_vertices.py), bends
    rounded, stretched to the tension a free wire would carry at 741 N
    (theory/uniaxial_stretch.py). Its two end faces, at the tuning pin and the hitch pin,
    are held. Contact stiffness k = E / r (stringing/contact_energy.py). The steel's forces
    run in force_dtype (32-bit by default, stepping/solid_forces.py); contact in 64-bit.
    """
    lame = lame_lambda(YOUNG_MODULUS_PA, SHEAR_MODULUS_PA)
    area = cross_section_area(DIAMETER_M)
    strain, thinning = uniaxial_stretch(TENSION_N, area, lame, SHEAR_MODULUS_PA)
    points, tangents, lengths = rounded_path(middle_c_path_vertices(), BEND_LENGTH_M, 1e-4)
    displacements = strung_displacements(mesh, points, tangents, lengths, strain, thinning)

    x = mesh.nodes_m[:, 0]
    held = np.isclose(x, x.min()) | np.isclose(x, x.max())
    model = SolidModel(
        geometry=reference_geometry(mesh, force_dtype),
        masses_kg=jnp.asarray(lumped_masses(mesh, DENSITY_KG_PER_M3)),
        free=jnp.asarray((~held).astype(np.float64)[:, None]),
        lame_lambda_pa=lame,
        shear_modulus_pa=SHEAR_MODULUS_PA,
    )
    areas = surface_areas(mesh)
    surface = np.flatnonzero(areas)
    contact = ContactModel(
        nodes=jnp.asarray(surface),
        slack_positions_m=jnp.asarray(mesh.nodes_m[surface]),
        areas_m2=jnp.asarray(areas[surface]),
        supports=middle_c_supports(),
        stiffness_pa_per_m=YOUNG_MODULUS_PA / (DIAMETER_M / 2),
    )
    return displacements, model, contact
