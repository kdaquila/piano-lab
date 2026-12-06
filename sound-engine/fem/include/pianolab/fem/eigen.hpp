#pragma once

#include <pianolab/fem/banded.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

/// The lowest eigenpairs of a structure (step 6.3): K x = lambda M x, with K a banded stiffness and
/// M a diagonal (lumped) mass, by shift-invert Lanczos. Each step solves with the factorised K, so
/// the lowest modes, the ones wanted, converge first. Deterministic: the same matrices give the
/// same modes, bit for bit, so renders stay repeatable.
namespace pianolab::fem {

/// Eigenpairs, lowest first.
struct Eigenpairs {
    std::vector<double> values;               ///< lambda, ascending
    std::vector<std::vector<double>> vectors; ///< each M-normalised: xᵀ M x = 1
};

/// The eigenpairs of K x = lambda M x with lambda <= `maxValue`, at most `maxCount` of them, lowest
/// first. `stiffness` is factorised here, so it can't be used as K afterwards. `mass` is M's
/// diagonal, all positive. Nothing when K isn't positive definite (part of the structure is free),
/// or when `stop` is asked to stop: it's checked every step.
///
/// A value exactly repeated (a symmetric structure's twin modes) may be found once only; real
/// boards have no such symmetry.
[[nodiscard]] std::optional<Eigenpairs> lowestEigenpairs(BandedMatrix& stiffness,
                                                         std::span<const double> mass,
                                                         double maxValue, std::size_t maxCount,
                                                         const std::stop_token& stop = {});

/// The eigenvalues of the symmetric tridiagonal matrix with diagonal `diagonal` and off-diagonal
/// `offDiagonal` (one shorter), by the QL method with implicit shifts, in no particular order;
/// with `vectors`, which holds rows of the identity on entry (e.g. only its last row), those rows
/// of the eigenvector matrix (column i belongs to value i). For the Lanczos steps; public to test.
[[nodiscard]] std::vector<double> tridiagonalEigen(std::span<const double> diagonal,
                                                   std::span<const double> offDiagonal,
                                                   std::vector<std::vector<double>>& vectors);

} // namespace pianolab::fem
