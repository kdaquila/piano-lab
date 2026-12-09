import math

import jax.numpy as jnp
import numpy as np
from beartype import beartype
from jaxtyping import jaxtyped

from fem_study.mesh.types.wire_mesh import WireMesh
from fem_study.solid.lumped_masses import lumped_masses
from fem_study.solid.reference_geometry import reference_geometry
from fem_study.stepping.accelerations import accelerations
from fem_study.stepping.explicit_step import State
from fem_study.stepping.types.solid_model import SolidModel


@jaxtyped(typechecker=beartype)
def plucked_wire(
    mesh: WireMesh,
    strain: float,
    amplitude_m: float,
    density_kg_per_m3: float,
    lame_lambda_pa: float,
    shear_modulus_pa: float,
    force_dtype: type = np.float64,
) -> tuple[State, SolidModel]:
    """A simple test wire: stretched between its two held ends, pulled up into a half-sine.

    A stand-in for a real pluck, with no supports and no stringing, for testing and timing
    the time steppers. The slack mesh is stretched along x by `strain`, thinning as a free
    wire would (b = -λa / (2(λ + μ)), as in the force tests), then lifted into
    w = amplitude·sin(π s), s running 0 to 1 between the ends, and let go from rest. Each
    cross-section is also tilted to follow the slope w' (a point at height z moves -z·w'
    along the wire), as a bent wire's sections do; lifting them without tilting would
    shear the wire, storing energy no pluck puts there. The end faces are held.

    The state is in 64-bit; force_dtype sets the precision of the force arithmetic
    (np.float32 for mixed precision, stepping/solid_forces.py). 64-bit JAX must be on.
    """
    a = ((1 + strain) ** 2 - 1) / 2
    b = -lame_lambda_pa * a / (2 * (lame_lambda_pa + shear_modulus_pa))
    positions = mesh.nodes_m * np.array([1 + strain, math.sqrt(1 + 2 * b), math.sqrt(1 + 2 * b)])
    x = mesh.nodes_m[:, 0]
    s = (x - x.min()) / (x.max() - x.min())
    slope = amplitude_m * np.pi / (positions[:, 0].max() - positions[:, 0].min())
    positions[:, 0] -= positions[:, 2] * slope * np.cos(np.pi * s)
    positions[:, 2] += amplitude_m * np.sin(np.pi * s)
    free = ((x > x.min()) & (x < x.max())).astype(float)[:, None]

    model = SolidModel(
        geometry=reference_geometry(mesh, force_dtype),
        masses_kg=jnp.asarray(lumped_masses(mesh, density_kg_per_m3), dtype=np.float64),
        free=jnp.asarray(free, dtype=np.float64),
        lame_lambda_pa=lame_lambda_pa,
        shear_modulus_pa=shear_modulus_pa,
    )
    start = jnp.asarray(positions - mesh.nodes_m, dtype=np.float64)
    zeros = jnp.zeros_like(start)
    return (start, zeros, accelerations(start, model)), model
