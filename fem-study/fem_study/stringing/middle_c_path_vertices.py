import math

import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped

from fem_study.strings.middle_c import LENGTH_M
from fem_study.strings.middle_c_layout import (
    AGRAFFE_BEND_DEG,
    AGRAFFE_OVERHANG_M,
    AGRAFFE_THICKNESS_M,
    BRIDGE_PIN_SPACING_M,
    DOWNBEARING_DEG,
    FRONT_LENGTH_M,
    REAR_LENGTH_M,
    SIDE_BEARING_DEG,
)


@jaxtyped(typechecker=beartype)
def middle_c_path_vertices() -> Float[np.ndarray, "5 3"]:
    """The corners of middle C's strung wire, as straight runs between its bends, in metres.

    0: the tuning pin end. 1: the agraffe's tuning-pin face, where the wire bends 2° up
    into the hole. 2: the bridge's front pin, where it turns 8° sideways (side bearing).
    3: the back pin, where it turns 8° back and 1° down (downbearing) as it leaves the
    bridge. 4: the hitch pin end. The speaking length runs level along x at z = 0.
    The runs' lengths add up to the layout's (strings/middle_c_layout.py), so the path is
    as long as the wire the mesh was cut for.
    """
    agraffe = AGRAFFE_OVERHANG_M - AGRAFFE_THICKNESS_M
    a, s, d = (math.radians(v) for v in (AGRAFFE_BEND_DEG, SIDE_BEARING_DEG, DOWNBEARING_DEG))
    v1 = np.array([agraffe, 0.0, 0.0])
    v0 = v1 + (FRONT_LENGTH_M + agraffe) * np.array([-math.cos(a), 0.0, -math.sin(a)])
    v2 = np.array([LENGTH_M, 0.0, 0.0])
    v3 = v2 + BRIDGE_PIN_SPACING_M * np.array([math.cos(s), -math.sin(s), 0.0])
    v4 = v3 + (REAR_LENGTH_M - BRIDGE_PIN_SPACING_M) * np.array([math.cos(d), 0.0, -math.sin(d)])
    return np.stack([v0, v1, v2, v3, v4])
