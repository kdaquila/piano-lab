#include <pianolab/fem/banded.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <span>

namespace pianolab::fem {

BandedMatrix::BandedMatrix(std::size_t size, std::size_t bandwidth)
    : n(size), band(bandwidth), data(size * (bandwidth + 1), 0.0) {}

void BandedMatrix::add(std::size_t i, std::size_t j, double value) {
    assert(!factorized);
    if (j > i) {
        std::swap(i, j);
    }
    assert(i - j <= band && i < n);
    data[index(i, j)] += value;
}

double BandedMatrix::at(std::size_t i, std::size_t j) const {
    if (j > i) {
        std::swap(i, j);
    }
    return i - j <= band ? data[index(i, j)] : 0.0;
}

void BandedMatrix::multiply(std::span<const double> x, std::span<double> y) const {
    assert(!factorized && x.size() == n && y.size() == n);
    std::ranges::fill(y, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t first = i > band ? i - band : 0;
        const double* row = &data[index(i, first)];
        double sum = 0.0;
        for (std::size_t j = first; j < i; ++j) {
            const double a = row[j - first];
            sum += a * x[j];
            y[j] += a * x[i]; // the upper half, by symmetry
        }
        y[i] += sum + (row[i - first] * x[i]);
    }
}

bool BandedMatrix::factorize() {
    assert(!factorized);
    // Row by row: L(i, j) = (A(i, j) - sum_k L(i, k) L(j, k)) / L(j, j), the sums running over the
    // columns both rows hold, which lie side by side in each row.
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t firstI = i > band ? i - band : 0;
        double* rowI = &data[index(i, firstI)];
        const double diagonal = rowI[i - firstI];
        for (std::size_t j = firstI; j <= i; ++j) {
            const std::size_t firstJ = j > band ? j - band : 0;
            const double* rowJ = &data[index(j, firstJ)];
            const std::size_t from = std::max(firstI, firstJ);
            double sum = rowI[j - firstI];
            for (std::size_t k = from; k < j; ++k) {
                sum -= rowI[k - firstI] * rowJ[k - firstJ];
            }
            if (j < i) {
                rowI[j - firstI] = sum / rowJ[j - firstJ];
            } else {
                // A pivot lost to rounding means a motion that costs nothing: not definite.
                if (!(sum > 1e-10 * diagonal)) {
                    return false;
                }
                rowI[i - firstI] = std::sqrt(sum);
            }
        }
    }
    factorized = true;
    return true;
}

void BandedMatrix::solve(std::span<double> b) const {
    assert(factorized && b.size() == n);
    // L y = b, forward.
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t first = i > band ? i - band : 0;
        const double* row = &data[index(i, first)];
        double sum = b[i];
        for (std::size_t k = first; k < i; ++k) {
            sum -= row[k - first] * b[k];
        }
        b[i] = sum / row[i - first];
    }
    // Lᵀ x = y, backward, a column of Lᵀ (a row of L) at a time.
    for (std::size_t i = n; i-- > 0;) {
        const std::size_t first = i > band ? i - band : 0;
        const double* row = &data[index(i, first)];
        b[i] /= row[i - first];
        const double xi = b[i];
        for (std::size_t k = first; k < i; ++k) {
            b[k] -= row[k - first] * xi;
        }
    }
}

} // namespace pianolab::fem
