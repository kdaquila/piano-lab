// Tests for the banded factorisation and the eigensolver (step 6.3), on matrices whose answers are
// known exactly.

#include <pianolab/fem/banded.hpp>
#include <pianolab/fem/eigen.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace {

namespace fem = pianolab::fem;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

/// The second-difference matrix (2 on the diagonal, -1 beside it), whose eigenvalues are
/// 2 - 2 cos(k pi / (n + 1)), k = 1..n.
fem::BandedMatrix secondDifference(std::size_t n) {
    fem::BandedMatrix a(n, 1);
    for (std::size_t i = 0; i < n; ++i) {
        a.add(i, i, 2.0);
        if (i + 1 < n) {
            a.add(i + 1, i, -1.0);
        }
    }
    return a;
}

double secondDifferenceValue(std::size_t k, std::size_t n) {
    return 2.0 -
           (2.0 * std::cos(static_cast<double>(k) * std::numbers::pi / static_cast<double>(n + 1)));
}

} // namespace

TEST_CASE("a banded matrix solves what it multiplies") {
    // A wider band, every entry in it filled, strongly diagonal so it's positive definite.
    const std::size_t n = 50;
    const std::size_t band = 7;
    fem::BandedMatrix a(n, band);
    for (std::size_t i = 0; i < n; ++i) {
        a.add(i, i, 20.0 + static_cast<double>(i % 3));
        for (std::size_t j = (i > band ? i - band : 0); j < i; ++j) {
            a.add(i, j, std::sin(static_cast<double>((i * 7) + j)));
        }
    }
    std::vector<double> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        x[i] = std::cos(static_cast<double>(i));
    }
    std::vector<double> b(n);
    a.multiply(x, b);
    REQUIRE(a.factorize());
    a.solve(b);
    for (std::size_t i = 0; i < n; ++i) {
        CHECK_THAT(b[i], WithinAbs(x[i], 1e-12));
    }
}

TEST_CASE("a matrix that isn't positive definite won't factorise") {
    fem::BandedMatrix a(2, 1);
    a.add(0, 0, 1.0);
    a.add(1, 1, 1.0);
    a.add(1, 0, 2.0);
    CHECK_FALSE(a.factorize());
}

TEST_CASE("a tridiagonal matrix's eigenvalues and eigenvectors are found") {
    const std::size_t n = 12;
    const std::vector<double> diagonal(n, 2.0);
    const std::vector<double> off(n - 1, -1.0);
    std::vector<std::vector<double>> vectors(n, std::vector<double>(n, 0.0));
    for (std::size_t i = 0; i < n; ++i) {
        vectors[i][i] = 1.0;
    }
    std::vector<double> values = fem::tridiagonalEigen(diagonal, off, vectors);
    // Each column is an eigenvector of its value.
    for (std::size_t c = 0; c < n; ++c) {
        for (std::size_t r = 0; r < n; ++r) {
            double av = 2.0 * vectors[r][c];
            if (r > 0) {
                av -= vectors[r - 1][c];
            }
            if (r + 1 < n) {
                av -= vectors[r + 1][c];
            }
            CHECK_THAT(av, WithinAbs(values[c] * vectors[r][c], 1e-12));
        }
    }
    std::ranges::sort(values);
    for (std::size_t k = 0; k < n; ++k) {
        CHECK_THAT(values[k], WithinAbs(secondDifferenceValue(k + 1, n), 1e-12));
    }
}

TEST_CASE("the lowest eigenpairs up to a value are all found, and no more") {
    const std::size_t n = 400;
    fem::BandedMatrix k = secondDifference(n);
    const std::vector<double> mass(n, 1.0);
    const double limit = 0.05; // the lowest 28 or so of 400
    const auto pairs = fem::lowestEigenpairs(k, mass, limit, 1000);
    REQUIRE(pairs.has_value());
    if (!pairs.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& pairsValue = *pairs;
    std::size_t expected = 0;
    while (secondDifferenceValue(expected + 1, n) <= limit) {
        ++expected;
    }
    REQUIRE(pairsValue.values.size() == expected);
    for (std::size_t i = 0; i < expected; ++i) {
        CHECK_THAT(pairsValue.values[i], WithinRel(secondDifferenceValue(i + 1, n), 1e-9));
        // M-normalised.
        double norm = 0.0;
        for (const double x : pairsValue.vectors[i]) {
            norm += x * x;
        }
        CHECK_THAT(norm, WithinAbs(1.0, 1e-9));
    }
}

TEST_CASE("the eigensolver stops at the count asked for, and is deterministic") {
    const std::size_t n = 300;
    const std::vector<double> mass(n, 2.0);
    fem::BandedMatrix a = secondDifference(n);
    fem::BandedMatrix b = secondDifference(n);
    const auto first = fem::lowestEigenpairs(a, mass, 1.0, 5);
    const auto second = fem::lowestEigenpairs(b, mass, 1.0, 5);
    REQUIRE(first.has_value());
    if (!first.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& firstValue = *first;
    REQUIRE(second.has_value());
    if (!second.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& secondValue = *second;
    REQUIRE(firstValue.values.size() == 5);
    CHECK(firstValue.values == secondValue.values);
    CHECK(firstValue.vectors == secondValue.vectors);
    // With M = 2 I the values halve.
    CHECK_THAT(firstValue.values[0], WithinRel(secondDifferenceValue(1, n) / 2.0, 1e-9));
}
