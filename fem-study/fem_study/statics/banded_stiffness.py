import numpy as np
from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.statics.add_to_band import add_to_band
from fem_study.statics.contact_stiffnesses import contact_stiffnesses
from fem_study.statics.element_stiffnesses import element_stiffnesses
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def banded_stiffness(
    displacements_m: Float[Array, "nodes 3"],
    model: SolidModel,
    contact: ContactModel | None,
    batch: int = 256,
) -> Float[np.ndarray, "band unknowns"]:
    """The whole stiffness matrix K at these displacements, stored as its upper band, in N/m.

    Unknown 3n + c is node n's displacement in direction c. The mesh is numbered slice by
    slice, so every element's unknowns lie within a few slices of each other and K is
    zero outside a band along its diagonal. Only the upper band is stored, LAPACK's layout
    (statics/add_to_band.py), b + 1 rows deep, with b the band's half-width (508 for
    middle C's wire, against 236,835 unknowns). Elements' stiffnesses
    (statics/element_stiffnesses.py) are added in batches, then each surface node's
    contact block (statics/contact_stiffnesses.py), if there are supports (contact is None
    for a wire touching nothing). A held unknown keeps a 1 on the
    diagonal and nothing else, so a solve leaves it where it is.
    Source: Golub and Van Loan (2013), section 4.3 (band matrices).
    """
    geometry = model.geometry
    elements = np.asarray(geometry.elements)
    dofs = (3 * elements[:, :, None] + np.arange(3)).reshape(len(elements), 81)
    half = int((dofs.max(axis=1) - dofs.min(axis=1)).max())
    free = np.repeat(np.asarray(model.free)[:, 0] > 0.5, 3)
    band = np.zeros((half + 1, 3 * displacements_m.shape[0]))

    for start in range(0, len(elements), batch):
        part = slice(start, start + batch)
        stiff = element_stiffnesses(
            displacements_m[geometry.elements[part]],
            geometry.shape_gradients[part].astype(displacements_m.dtype),
            geometry.point_volumes[part].astype(displacements_m.dtype),
            model.lame_lambda_pa,
            model.shear_modulus_pa,
        )
        d = dofs[part]
        rows, cols = np.repeat(d, 81, axis=1).ravel(), np.tile(d, (1, 81)).ravel()
        add_to_band(band, free, rows, cols, np.asarray(stiff).ravel())

    if contact is not None:
        blocks = np.asarray(contact_stiffnesses(displacements_m, contact))
        d = 3 * np.asarray(contact.nodes)[:, None].astype(np.int64) + np.arange(3)
        rows, cols = np.repeat(d, 3, axis=1).ravel(), np.tile(d, (1, 3)).ravel()
        add_to_band(band, free, rows, cols, blocks.ravel())
    band[half, ~free] = 1.0
    return band
