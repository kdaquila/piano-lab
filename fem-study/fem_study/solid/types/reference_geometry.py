from dataclasses import dataclass

import jax
from beartype import beartype
from jaxtyping import Array, Float, Int, jaxtyped


@jax.tree_util.register_dataclass
@jaxtyped(typechecker=beartype)
@dataclass(frozen=True)
class ReferenceGeometry:
    """What the energy needs to know about the slack wire, worked out once before stepping.

    At each element's 27 Gauss points: how each node's shape function changes with
    position in the slack wire (∂N/∂X), and how much slack volume that point stands for
    (its Gauss weight times det J). Computing these once is what makes each force
    evaluation cheap. Memory: about 150 MB for middle C's mesh in 64-bit. Registered with
    JAX as a pytree, so it can be passed into compiled (jax.jit) functions.
    """

    # Each element's 27 node indices, as in WireMesh.
    elements: Int[Array, "elements 27"]
    # ∂N_n/∂X at each Gauss point, in 1/m.
    shape_gradients: Float[Array, "elements points 27 3"]
    # The slack volume each Gauss point stands for, in m³; they add up to the wire's volume.
    point_volumes: Float[Array, "elements points"]
