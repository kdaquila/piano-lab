import itertools

import numpy as np
import pytest

from fem_study.elements.hex27_shape_gradients import hex27_shape_gradients
from fem_study.elements.quadratic_lagrange import quadratic_lagrange


def test_each_parabola_is_one_at_its_node_and_zero_at_the_others() -> None:
    """N_a(ξ_b) = 1 if a = b, else 0, at ξ = -1, 0, 1."""
    table = np.array([quadratic_lagrange(xi)[0] for xi in (-1.0, 0.0, 1.0)])

    assert table == pytest.approx(np.eye(3))


def test_gradients_reproduce_a_stretched_box() -> None:
    """A box 2 by 3 by 4, mapped from the unit cube, has J = diag(1, 1.5, 2) everywhere."""
    lattice = np.array(list(itertools.product((-1.0, 0.0, 1.0), repeat=3)))[:, ::-1]
    nodes = lattice * np.array([1.0, 1.5, 2.0])

    for point in [(0.3, -0.7, 0.1), (1.0, 1.0, -1.0)]:
        jacobian = nodes.T @ hex27_shape_gradients(*point)
        assert jacobian == pytest.approx(np.diag([1.0, 1.5, 2.0]))
