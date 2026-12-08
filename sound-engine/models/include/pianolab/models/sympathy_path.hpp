#pragma once

#include <pianolab/engine_core/keyboard.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>

/// The way one key's strings' motion takes to another's (step 6.6), as both ends of it need to
/// know it: the board works out its motion at the bridge points a stride of samples apart, from
/// each key's force on it made smooth enough to be taken that seldom, and hands it on a fixed
/// time late, filled in between the strides. The keys take it back out of what they're handed:
/// each partial is a narrow resonance, so at its own frequency all of that is one complex gain,
/// undone exactly there (see `pathAt`).
namespace pianolab::models {

/// The least rate, in hertz, at which the board's motion at the bridge points is worked out:
/// over three times `sympathyTop`, so the smoothing before it (`sympathySections`) passes
/// everything up to that and holds back most of what would fold down onto it.
inline constexpr double sympathyRate = 16'000.0;

/// How late, in samples, the board's motion reaches the keys: they render a stretch before the
/// board takes it (see `engine_core::Carries`).
inline constexpr std::size_t sympathyDelay = engine_core::keyStretch + engine_core::bodyBlock;

/// How many samples apart the board's motion is worked out at `sampleRate`: the most that keeps
/// its rate at `sympathyRate` or above.
[[nodiscard]] inline std::size_t sympathyStride(double sampleRate) noexcept {
    const double ratio = std::floor(sampleRate / sympathyRate);
    return ratio >= 1.0 ? static_cast<std::size_t>(ratio) : 1;
}

/// A second-order section's b0, b1, b2, a1, a2 (a0 = 1).
using Section = std::array<double, 5>;

/// The smoothing each key's force passes before the board takes it a stride apart: a sixth-order
/// Butterworth low-pass at 0.4 times the stride's rate, as three second-order sections whose Qs
/// are the sixth-order Butterworth's, by the bilinear transform (Bristow-Johnson, "Cookbook
/// formulae for audio EQ biquad filter coefficients"). With no stride, it passes everything.
[[nodiscard]] inline std::array<Section, 3> sympathySections(double sampleRate) noexcept {
    std::array<Section, 3> sections{
        {{1.0, 0.0, 0.0, 0.0, 0.0}, {1.0, 0.0, 0.0, 0.0, 0.0}, {1.0, 0.0, 0.0, 0.0, 0.0}}};
    const std::size_t stride = sympathyStride(sampleRate);
    if (stride == 1) {
        return sections;
    }
    const std::array<double, 3> qs{0.51763809020504152, 0.70710678118654752,
                                   1.9318516525781366};
    const double cutoff = 0.4 * sampleRate / static_cast<double>(stride);
    const double w0 = 2.0 * std::numbers::pi * cutoff / sampleRate;
    const double cosine = std::cos(w0);
    for (std::size_t s = 0; s < 3; ++s) {
        const double alpha = std::sin(w0) / (2.0 * qs.at(s));
        const double a0 = 1.0 + alpha;
        sections.at(s) = {(1.0 - cosine) / 2.0 / a0, (1.0 - cosine) / a0,
                          (1.0 - cosine) / 2.0 / a0, -2.0 * cosine / a0, (1.0 - alpha) / a0};
    }
    return sections;
}

/// What the way does to a partial at `frequency` hertz, at `sampleRate`, besides the delay: the
/// smoothing's response there, times the filling in between strides, a straight line from one to
/// the next, whose response is sinc^2 of the frequency over the stride's rate.
[[nodiscard]] inline std::complex<double> pathAt(double frequency, double sampleRate) noexcept {
    using Complex = std::complex<double>;
    const std::size_t stride = sympathyStride(sampleRate);
    if (stride == 1) {
        return {1.0, 0.0};
    }
    const Complex z = std::exp(Complex{0.0, -2.0 * std::numbers::pi * frequency / sampleRate});
    Complex response{1.0, 0.0};
    for (const Section& s : sympathySections(sampleRate)) {
        response *= (s[0] + (s[1] * z) + (s[2] * z * z)) / (1.0 + (s[3] * z) + (s[4] * z * z));
    }
    const double x = std::numbers::pi * frequency * static_cast<double>(stride) / sampleRate;
    const double sinc = x > 0.0 ? std::sin(x) / x : 1.0;
    return response * sinc * sinc;
}

} // namespace pianolab::models
