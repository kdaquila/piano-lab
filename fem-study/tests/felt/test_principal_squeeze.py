import itertools

import jax
import jax.numpy as jnp
import numpy as np

from fem_study.felt.squeeze_energy import squeeze_energy
from fem_study.felt.step_energy_density import step_energy_density
from fem_study.felt.stretch_tensor import stretch_tensor
from fem_study.felt.types.felt_law import FeltLaw

LAW = FeltLaw(1e10, 4.4, 0.99, 2e-6, 10e6, 5e6, 0.6e6)
# Squeezed to 100 MPa at c = 0.1, far past G = 5 MPa: the old per-axis law buckled here.
HARD = FeltLaw(1e8 / 0.1**7.8, 7.8, 0.99, 2e-6, 10e6, 5e6, 0.6e6)
CARRIED = jnp.array([[-3e5, 1e4, 0.0], [1e4, -1e5, 2e4], [0.0, 2e4, -5e4]])


def potential(f: jnp.ndarray, law: FeltLaw) -> jnp.ndarray:
    """Squeeze energy plus a carried-stress term, as a function of F's nine entries."""
    deformation = f.reshape(3, 3)
    stretches = stretch_tensor(deformation.T @ deformation)
    return squeeze_energy(stretches, law) + jnp.sum(CARRIED * (jnp.eye(3) - stretches))


def potential_by_eigh(f: jnp.ndarray, law: FeltLaw) -> jnp.ndarray:
    """The same potential through JAX's own eigh derivatives (fine at distinct stretches)."""
    deformation = f.reshape(3, 3)
    squares, directions = jnp.linalg.eigh(deformation.T @ deformation)
    principal = jnp.sqrt(squares)
    stretches = directions @ jnp.diag(principal) @ directions.T
    p = law.exponent
    psi = jnp.sum(law.instant_modulus_pa * jnp.maximum(1 - principal, 0) ** (p + 1) / (p + 1))
    return psi + jnp.sum(CARRIED * (jnp.eye(3) - stretches))


def test_derivatives_match_eigh_where_the_stretches_differ() -> None:
    """Gradient and Hessian agree with plain eigenvalue derivatives at a generic squeeze."""
    rng = np.random.default_rng(1)
    f = jnp.asarray(np.diag([0.93, 0.85, 1.03]) + 0.05 * rng.normal(size=(3, 3))).ravel()
    for ours, theirs in [
        (jax.grad(potential)(f, LAW), jax.grad(potential_by_eigh)(f, LAW)),
        (jax.hessian(potential)(f, LAW), jax.hessian(potential_by_eigh)(f, LAW)),
    ]:
        assert float(jnp.max(jnp.abs(ours - theirs))) < 1e-12 * float(jnp.max(jnp.abs(theirs)))


def test_the_hessian_stays_finite_where_stretches_are_equal() -> None:
    """The Hessian stays finite and is the gradient's derivative where stretches are equal.

    Checked at rest, squeezed along one axis and squeezed evenly, by central differences.
    """
    for diagonal in ([1.0, 1.0, 1.0], [1.0, 0.9, 1.0], [0.9, 0.9, 0.9]):
        f = jnp.diag(jnp.array(diagonal)).ravel()
        hessian = jax.hessian(potential)(f, LAW)
        h = 1e-6
        rows = [
            (jax.grad(potential)(f + h * e, LAW) - jax.grad(potential)(f - h * e, LAW)) / (2 * h)
            for e in jnp.eye(9)
        ]
        differences = jnp.stack(rows)
        assert bool(jnp.all(jnp.isfinite(hessian)))
        scale = max(float(jnp.max(jnp.abs(differences))), 1.0)
        assert float(jnp.max(jnp.abs(hessian - differences))) < 1e-7 * scale


def test_shearing_a_squeezed_point_squeezes_it_more() -> None:
    """Sliding the top of a squeezed square sideways raises its squeeze energy."""
    energies = []
    for s in (0.0, 0.05, 0.1, 0.2):
        deformation = jnp.array([[1.0, s, 0.0], [0.0, 0.9, 0.0], [0.0, 0.0, 1.0]])
        energies.append(float(squeeze_energy(stretch_tensor(deformation.T @ deformation), LAW)))
    assert all(b > a for a, b in itertools.pairwise(energies))


def test_a_hard_squeezed_point_resists_every_rank_one_motion() -> None:
    """A felt point squeezed to 100 MPa resists every rank-one motion.

    Legendre–Hadamard: ∂²Π/∂F² : (a⊗b)(a⊗b) > 0 for every pair of directions a, b, so
    the felt can't buckle. Checked with the sides just squeezed (0.999), where without E₀
    they'd have no stiffness at all, just stretched (1.001), and squeezed and stretched.
    E₀ covers squeezes up to σ ≈ E₀·p·(1 + λ)²/(1 - λ), about 170 MPa here.
    """

    def density(f: jnp.ndarray) -> jnp.ndarray:
        """The step potential density as a function of F's nine entries."""
        deformation = f.reshape(3, 3)
        strains = 0.5 * (deformation.T @ deformation - jnp.eye(3))
        return step_energy_density(strains, jnp.eye(3), jnp.zeros((3, 3)), HARD, 1.0)

    rng = np.random.default_rng(0)
    a = rng.normal(size=(20000, 3))
    b = rng.normal(size=(20000, 3))
    a /= np.linalg.norm(a, axis=1, keepdims=True)
    b /= np.linalg.norm(b, axis=1, keepdims=True)
    for sides in ([0.999, 0.999], [1.001, 1.001], [0.97, 1.02]):
        deformation = jnp.diag(jnp.array([sides[0], 0.9, sides[1]]))
        hessian = np.asarray(jax.hessian(density)(deformation.ravel())).reshape(3, 3, 3, 3)
        curvature = np.einsum("iJkL,ni,nJ,nk,nL->n", hessian, a, b, a, b)
        assert curvature.min() > 0
