from beartype import beartype
from jaxtyping import Array, Float, jaxtyped

from fem_study.stepping.solid_forces import solid_forces
from fem_study.stepping.types.solid_model import SolidModel
from fem_study.stringing.contact_forces import contact_forces
from fem_study.stringing.types.contact_model import ContactModel


@jaxtyped(typechecker=beartype)
def out_of_balance(
    displacements_m: Float[Array, "nodes 3"], model: SolidModel, contact: ContactModel
) -> Float[Array, "nodes 3"]:
    """The net force on each free node from the steel and the supports, in newtons.

    Zero everywhere once the wire is at rest on its supports; held nodes count as balanced.
    """
    total = solid_forces(displacements_m, model) + contact_forces(displacements_m, contact)
    return model.free * total
