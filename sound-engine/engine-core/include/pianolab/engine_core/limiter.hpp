#pragma once

#include <pianolab/engine_core/keyboard.hpp>

#include <algorithm>
#include <cmath>

/// The output's limiter: what keeps the live output inside full scale, where a device would clip
/// it, so the volume can go well above the level at which the loudest key alone just reaches it.
///
/// A piano's peaks stand far above its sound: a strike's first moment is 14 to 16 dB above its
/// first second's average. So a volume that keeps every strike inside full scale leaves the notes
/// quiet; one loud enough to hear them puts the loudest strikes and chords over it. The limiter
/// turns the whole output down, both ears alike, the moment a sample would pass the ceiling, by
/// just enough, and lets it back up over `limiterRelease`. Below the ceiling it does nothing: the
/// piano's own dynamics are the physics', and it only ever acts on the output, never on what a
/// key or the board does.
///
/// It looks at each sample as it comes, adding no latency: a key pressed is heard as soon as
/// without it. Its turn down is instant, a step where it starts, which is what keeps the output
/// inside the ceiling without looking ahead.
namespace pianolab::engine_core {

/// The most a sample may reach out of the limiter: just under full scale, leaving a little room
/// for a device's converter, which may pass between samples a little above them.
inline constexpr float limiterCeiling = 0.95F;

/// How long the limiter takes to let the output back up after turning it down, in seconds: the
/// time constant of its return. Long against a note's period, so it doesn't ride the waveform and
/// distort it; short against a phrase, so a loud chord doesn't leave the notes after it quiet.
inline constexpr double limiterRelease = 0.1;

/// The limiter's state.
struct Limiter {
    /// The gain it's applying now: 1 when it isn't acting.
    float gain = 1.0F;
    /// How much of the way back to 1 the gain comes each sample.
    float recovery = 0.0F;
};

/// A limiter for output at `sampleRate` hertz.
[[nodiscard]] inline Limiter makeLimiter(double sampleRate) noexcept {
    const double rate = sampleRate > 0.0 ? sampleRate : 48'000.0;
    return Limiter{.gain = 1.0F,
                   .recovery = static_cast<float>(1.0 - std::exp(-1.0 / (limiterRelease * rate)))};
}

/// Limits `out` in place to `limiterCeiling`, carrying the limiter's state from block to block.
/// Real-time safe. Non-finite samples are left for the engine's own check, which has already
/// replaced them.
inline void limit(Limiter& limiter, Stereo out) noexcept {
    float gain = limiter.gain;
    for (std::size_t i = 0; i < out.size(); ++i) {
        gain += (1.0F - gain) * limiter.recovery;
        const float peak = std::max(std::abs(out.left[i]), std::abs(out.right[i]));
        if (peak * gain > limiterCeiling) {
            gain = limiterCeiling / peak;
        }
        // Held to the ceiling too: the division above may round a hair over it.
        out.left[i] = std::clamp(out.left[i] * gain, -limiterCeiling, limiterCeiling);
        out.right[i] = std::clamp(out.right[i] * gain, -limiterCeiling, limiterCeiling);
    }
    limiter.gain = gain;
}

} // namespace pianolab::engine_core
