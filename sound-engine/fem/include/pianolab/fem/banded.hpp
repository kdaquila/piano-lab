#pragma once

#include <cstddef>
#include <span>
#include <vector>

/// Banded symmetric matrices (step 6.3): the stiffness of a meshed plate, whose every row couples
/// only to rows a few hundred away once its nodes are numbered row by row. Stored and factorised
/// in that band, so a board of tens of thousands of unknowns takes megabytes and a second, not
/// gigabytes and minutes.
namespace pianolab::fem {

/// A symmetric matrix of size `size` whose entries (i, j) are zero when |i - j| > `bandwidth`,
/// stored as its lower band, row by row. Built by `add`, then `factorize`d (Cholesky, A = L Lᵀ),
/// after which `solve` solves A x = b.
class BandedMatrix {
public:
    BandedMatrix(std::size_t size, std::size_t bandwidth);

    [[nodiscard]] std::size_t size() const noexcept { return n; }
    [[nodiscard]] std::size_t bandwidth() const noexcept { return band; }

    /// Adds `value` to entries (i, j) and (j, i). Requires |i - j| <= bandwidth, and that the
    /// matrix isn't factorised yet.
    void add(std::size_t i, std::size_t j, double value);

    /// Entry (i, j), before factorising; 0 outside the band.
    [[nodiscard]] double at(std::size_t i, std::size_t j) const;

    /// y = A x. Before factorising.
    void multiply(std::span<const double> x, std::span<double> y) const;

    /// Factorises in place (Cholesky). False when the matrix isn't positive definite, which for a
    /// stiffness means a part of the structure is free to move without bending (nothing holds it).
    [[nodiscard]] bool factorize();

    /// Solves A x = b in place (b becomes x). Requires `factorize` to have succeeded.
    void solve(std::span<double> b) const;

private:
    /// Where entry (i, j), j <= i, sits: row i holds columns i - band .. i.
    [[nodiscard]] std::size_t index(std::size_t i, std::size_t j) const noexcept {
        return (i * (band + 1)) + (j + band - i);
    }

    std::size_t n;
    std::size_t band;
    std::vector<double> data;
    bool factorized = false;
};

} // namespace pianolab::fem
