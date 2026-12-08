// Tests for the output's limiter: it keeps the output inside its ceiling, does nothing below it,
// and lets the level back up over its release.

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/limiter.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
using Catch::Matchers::WithinRel;

constexpr double rate = 48'000.0;

/// A sine of `amplitude` at `hz`, `count` samples, in both ears.
std::vector<float> sine(double amplitude, double hz, std::size_t count) {
    std::vector<float> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = static_cast<float>(
            amplitude * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    }
    return out;
}

float loudest(const std::vector<float>& samples) {
    float most = 0.0F;
    for (const float sample : samples) {
        most = std::max(most, std::abs(sample));
    }
    return most;
}

} // namespace

TEST_CASE("below its ceiling the limiter leaves the output alone") {
    auto limiter = ec::makeLimiter(rate);
    auto left = sine(0.9, 440.0, 4'800);
    auto right = sine(0.5, 220.0, 4'800);
    const auto keptLeft = left;
    const auto keptRight = right;
    ec::limit(limiter, {.left = left, .right = right});
    CHECK(left == keptLeft);
    CHECK(right == keptRight);
    CHECK(limiter.gain == 1.0F);
}

TEST_CASE("the limiter keeps both ears inside its ceiling, turning both down alike") {
    auto limiter = ec::makeLimiter(rate);
    auto left = sine(4.0, 440.0, 4'800); // 12 dB over full scale
    auto right = sine(1.0, 440.0, 4'800);
    ec::limit(limiter, {.left = left, .right = right});
    CHECK(loudest(left) <= ec::limiterCeiling);
    // The right ear, under the ceiling itself, is turned down with the left: the picture holds.
    CHECK_THAT(static_cast<double>(loudest(right)),
               WithinRel(static_cast<double>(ec::limiterCeiling) / 4.0, 0.02));
}

TEST_CASE("the limiter carries its state from block to block") {
    // One long block, or the same in pieces: the same output.
    auto whole = ec::makeLimiter(rate);
    auto pieces = ec::makeLimiter(rate);
    auto left = sine(3.0, 330.0, 2'400);
    auto right = left;
    auto leftInPieces = left;
    auto rightInPieces = right;
    ec::limit(whole, {.left = left, .right = right});
    const ec::Stereo split{.left = leftInPieces, .right = rightInPieces};
    for (std::size_t start = 0; start < 2'400; start += 64) {
        ec::limit(pieces, split.subspan(start, std::min<std::size_t>(64, 2'400 - start)));
    }
    CHECK(left == leftInPieces);
    CHECK(whole.gain == pieces.gain);
}

TEST_CASE("after a loud moment the limiter lets the level back up over its release") {
    auto limiter = ec::makeLimiter(rate);
    std::vector<float> spike{8.0F};
    std::vector<float> other{0.0F};
    ec::limit(limiter, {.left = spike, .right = other});
    CHECK_THAT(static_cast<double>(spike[0]),
               WithinRel(static_cast<double>(ec::limiterCeiling), 1e-6));
    // Quiet after it: the gain comes back from 0.95/8 toward 1, about 63% of the way in one
    // release time, and all but 1% of it in five.
    const auto release = static_cast<std::size_t>(ec::limiterRelease * rate);
    std::vector<float> quiet(release, 0.1F);
    std::vector<float> quietRight(release, 0.0F);
    ec::limit(limiter, {.left = quiet, .right = quietRight});
    const double start = ec::limiterCeiling / 8.0;
    CHECK_THAT(static_cast<double>(limiter.gain),
               WithinRel(1.0 - ((1.0 - start) * std::exp(-1.0)), 0.01));
    std::vector<float> longer(4 * release, 0.1F);
    std::vector<float> longerRight(4 * release, 0.0F);
    ec::limit(limiter, {.left = longer, .right = longerRight});
    CHECK(limiter.gain > 0.99F);
}
