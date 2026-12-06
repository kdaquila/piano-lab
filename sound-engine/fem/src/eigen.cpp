#include <pianolab/fem/banded.hpp>
#include <pianolab/fem/eigen.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace pianolab::fem {

namespace {

double dot(std::span<const double> a, std::span<const double> b) noexcept {
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += a[i] * b[i];
    }
    return sum;
}

/// a -= s b
void subtract(std::span<double> a, double s, std::span<const double> b) noexcept {
    for (std::size_t i = 0; i < a.size(); ++i) {
        a[i] -= s * b[i];
    }
}

/// A deterministic start: values spread over [-1, 1] by a fixed linear congruential sequence, so
/// that no mode is missed for lying orthogonal to it, and every run is the same.
std::vector<double> startVector(std::size_t n, std::uint64_t seed) {
    std::vector<double> v(n);
    std::uint64_t state = seed;
    for (double& x : v) {
        state = (state * 6364136223846793005ULL) + 1442695040888963407ULL;
        x = (static_cast<double>(state >> 11U) * 0x1.0p-53 * 2.0) - 1.0;
    }
    return v;
}

/// How often the Lanczos steps stop to see which modes have converged.
constexpr std::size_t checkEvery = 20;

/// A Ritz pair counts as converged when its residual is this small, relative to it.
constexpr double tolerance = 1e-9;

} // namespace

std::vector<double> tridiagonalEigen(std::span<const double> diagonal,
                                     std::span<const double> offDiagonal,
                                     std::vector<std::vector<double>>& vectors) {
    const auto n = static_cast<std::ptrdiff_t>(diagonal.size());
    std::vector<double> d(diagonal.begin(), diagonal.end());
    std::vector<double> e(diagonal.size(), 0.0);
    std::ranges::copy(offDiagonal, e.begin());
    const auto rotate = [&vectors](std::ptrdiff_t i, double s, double c) {
        for (auto& row : vectors) {
            const auto a = static_cast<std::size_t>(i);
            const double f = row[a + 1];
            row[a + 1] = (s * row[a]) + (c * f);
            row[a] = (c * row[a]) - (s * f);
        }
    };
    for (std::ptrdiff_t l = 0; l < n; ++l) {
        int iterations = 0;
        std::ptrdiff_t m = l;
        do {
            for (m = l; m < n - 1; ++m) {
                const double dd = std::abs(d[static_cast<std::size_t>(m)]) +
                                  std::abs(d[static_cast<std::size_t>(m + 1)]);
                if (std::abs(e[static_cast<std::size_t>(m)]) <=
                    std::numeric_limits<double>::epsilon() * dd) {
                    break;
                }
            }
            if (m == l) {
                break;
            }
            if (++iterations > 60) {
                break; // never seen: accept the value as it stands
            }
            const auto at = [](std::vector<double>& v, std::ptrdiff_t i) -> double& {
                return v[static_cast<std::size_t>(i)];
            };
            double g = (at(d, l + 1) - at(d, l)) / (2.0 * at(e, l));
            double r = std::hypot(g, 1.0);
            g = at(d, m) - at(d, l) + (at(e, l) / (g + std::copysign(r, g)));
            double s = 1.0;
            double c = 1.0;
            double p = 0.0;
            bool underflow = false;
            for (std::ptrdiff_t i = m - 1; i >= l; --i) {
                const double f = s * at(e, i);
                const double b = c * at(e, i);
                r = std::hypot(f, g);
                at(e, i + 1) = r;
                if (r == 0.0) {
                    at(d, i + 1) -= p;
                    at(e, m) = 0.0;
                    underflow = true;
                    break;
                }
                s = f / r;
                c = g / r;
                g = at(d, i + 1) - p;
                r = ((at(d, i) - g) * s) + (2.0 * c * b);
                p = s * r;
                at(d, i + 1) = g + p;
                g = (c * r) - b;
                rotate(i, s, c);
            }
            if (underflow) {
                continue;
            }
            at(d, l) -= p;
            at(e, l) = g;
            at(e, m) = 0.0;
        } while (m != l);
    }
    return d;
}

std::optional<Eigenpairs> lowestEigenpairs(BandedMatrix& stiffness, std::span<const double> mass,
                                           double maxValue, std::size_t maxCount,
                                           const std::stop_token& stop) {
    const std::size_t n = stiffness.size();
    assert(mass.size() == n);
    if (!stiffness.factorize()) {
        return std::nullopt;
    }
    Eigenpairs result;
    if (n == 0 || maxCount == 0) {
        return result;
    }

    // Lanczos on Op = K^-1 M, which is symmetric in the M inner product <a, b> = aᵀ M b. Its
    // largest eigenvalues theta = 1/lambda are the lowest modes, and come first.
    std::vector<std::vector<double>> q;  // the Lanczos vectors, M-orthonormal
    std::vector<std::vector<double>> mq; // M times each
    std::vector<double> alpha;
    std::vector<double> beta; // beta[j] joins step j to step j + 1
    const auto times = [&mass](std::span<const double> v) {
        std::vector<double> out(v.size());
        for (std::size_t i = 0; i < v.size(); ++i) {
            out[i] = mass[i] * v[i];
        }
        return out;
    };
    // Makes `v` M-orthogonal to every Lanczos vector so far (twice over: once is not enough in
    // floating point), and returns its M-norm.
    const auto orthogonalise = [&](std::vector<double>& v) {
        for (int pass = 0; pass < 2; ++pass) {
            for (std::size_t i = 0; i < q.size(); ++i) {
                subtract(v, dot(mq[i], v), q[i]);
            }
        }
        return std::sqrt(dot(v, times(v)));
    };
    std::uint64_t seed = 1;
    const auto addVector = [&](std::vector<double> v, double norm) {
        for (double& x : v) {
            x /= norm;
        }
        mq.push_back(times(v));
        q.push_back(std::move(v));
    };
    {
        std::vector<double> v = startVector(n, seed);
        const double norm = orthogonalise(v);
        addVector(std::move(v), norm);
    }

    const double thetaCut = 1.0 / maxValue;
    double thetaScale = 0.0; // the largest theta seen: how small a residual is
    std::vector<double> lastRowValues;
    for (std::size_t j = 0;; ++j) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        std::vector<double> w = mq[j];
        stiffness.solve(w);
        const double a = dot(mq[j], w);
        alpha.push_back(a);
        subtract(w, a, q[j]);
        if (j > 0) {
            subtract(w, beta[j - 1], q[j - 1]);
        }
        double b = orthogonalise(w);
        thetaScale = std::max(thetaScale, std::abs(a));

        const bool full = j + 1 == n;
        const bool breakdown = b <= 1e-12 * thetaScale;
        if (full || breakdown || (j + 1) % checkEvery == 0) {
            // The Ritz values so far, and each one's residual |b s_last|.
            std::vector<std::vector<double>> last{std::vector<double>(j + 1, 0.0)};
            last[0][j] = 1.0;
            const std::vector<double> theta =
                tridiagonalEigen(alpha, std::span<const double>(beta).first(j), last);
            // Done when, from the largest down, every Ritz value in range has converged, up to
            // the count asked for, and the first one past the cut has converged too (so nothing
            // more lies in range).
            std::vector<std::size_t> order(j + 1);
            std::ranges::iota(order, std::size_t{0});
            std::ranges::sort(
                order, [&theta](std::size_t x, std::size_t y) { return theta[x] > theta[y]; });
            bool done = full;
            std::size_t found = 0;
            for (const std::size_t i : order) {
                const bool converged =
                    breakdown || std::abs(b * last[0][i]) <= tolerance * thetaScale;
                if (!converged) {
                    break;
                }
                if (theta[i] < thetaCut) {
                    done = true; // converged past the cut
                    break;
                }
                if (++found == maxCount) {
                    done = true;
                    break;
                }
            }
            if (done) {
                break;
            }
            if (breakdown) {
                // An invariant subspace is found: carry on from a fresh start, orthogonal to it.
                // (beta = 0 keeps the tridiagonal matrix block-diagonal.)
                std::vector<double> v;
                double norm = 0.0;
                while (norm <= 1e-8) {
                    v = startVector(n, ++seed);
                    norm = orthogonalise(v);
                }
                beta.push_back(0.0);
                addVector(std::move(v), norm);
                continue;
            }
        }
        beta.push_back(b);
        addVector(std::move(w), b);
    }

    // The converged pairs in range: x = sum_j q_j s_j, and lambda = 1/theta.
    const std::size_t k = alpha.size();
    std::vector<std::vector<double>> s(k, std::vector<double>(k, 0.0));
    for (std::size_t i = 0; i < k; ++i) {
        s[i][i] = 1.0;
    }
    const std::vector<double> theta =
        tridiagonalEigen(alpha, std::span<const double>(beta).first(k - 1), s);
    std::vector<std::size_t> order(k);
    std::ranges::iota(order, std::size_t{0});
    std::ranges::sort(order,
                      [&theta](std::size_t x, std::size_t y) { return theta[x] > theta[y]; });
    for (const std::size_t i : order) {
        if (theta[i] < thetaCut || result.values.size() == maxCount) {
            break;
        }
        std::vector<double> x(n, 0.0);
        for (std::size_t r = 0; r < k; ++r) {
            const double c = s[r][i];
            for (std::size_t t = 0; t < n; ++t) {
                x[t] += c * q[r][t];
            }
        }
        result.values.push_back(1.0 / theta[i]);
        result.vectors.push_back(std::move(x));
    }
    return result;
}

} // namespace pianolab::fem
