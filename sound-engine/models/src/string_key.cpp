#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace pianolab::models {

engine_core::Validated<StringConfig> validate(const StringConfig& config, std::string_view prefix) {
    std::vector<engine_core::Error> errors;
    StringConfig checked = engine_core::checkFields(config, prefix, stringConfigFields, errors);
    return {.config = engine_core::detail::makeValid(checked), .errors = std::move(errors)};
}

double t60Coeff(double t60Seconds, double sampleRate) noexcept {
    // An exponential glide closes a fraction c of the remaining gap each sample, so after n
    // samples the gap is (1 - c)^n. A 60 dB drop is a factor of 1000: (1 - c)^n = 1/1000, so
    // c = 1 - exp(-ln(1000) / n).
    constexpr double sixtyDecibels = 1000.0;
    const double samples = std::max(t60Seconds * sampleRate, 1.0);
    return 1.0 - std::exp(-std::log(sixtyDecibels) / samples);
}

double decayT60(const StringConfig& config, int note) noexcept {
    constexpr double span = engine_core::highestNote - engine_core::lowestNote;
    const double along = std::clamp((note - engine_core::lowestNote) / span, 0.0, 1.0);
    return config.decayT60Low * std::pow(config.decayT60High / config.decayT60Low, along);
}

namespace {

/// The factor a level is multiplied by each sample to fall 60 dB in `t60Seconds`.
double t60Rate(double t60Seconds, double sampleRate) noexcept {
    return 1.0 - t60Coeff(t60Seconds, sampleRate);
}

} // namespace

StringKey makeStringKey(int note, double frequency, const engine_core::Valid<StringConfig>& config,
                        double sampleRate) noexcept {
    const double held = decayT60(*config, note);
    const bool damped = std::cmp_less_equal(note, config->highestDamper);
    // Once released, a damped string dies at the damper's pace, or its own if that's faster.
    const double released = damped ? std::min(held, config->releaseT60) : held;

    StringCoeffs coeffs{
        .modes = {},
        .modeCount = config->detail,
        .gain = config->gain,
        .attackCoeff = t60Coeff(config->attackT60, sampleRate),
        .heldRate = t60Rate(held, sampleRate),
        .releasedRate = t60Rate(released, sampleRate),
        .silenceThreshold = config->silenceThreshold,
    };
    const double step = 2.0 * std::numbers::pi * frequency / sampleRate;
    coeffs.modes[0] = {.cosStep = std::cos(step), .sinStep = std::sin(step), .weight = 1.0};
    return {.coeffs = coeffs, .state = {}};
}

StringKey strike(StringKey key, float velocity) noexcept {
    key.state.level = static_cast<double>(velocity) * key.coeffs.gain;
    key.state.released = false;
    return key;
}

StringKey release(StringKey key) noexcept {
    key.state.released = true;
    return key;
}

StringKey renderAdd(StringKey key, std::span<float> out) noexcept {
    // Mutation on purpose: this is the per-sample hot loop, so it updates a local copy of the
    // state in place and returns it at the end.
    StringState& state = key.state;
    const StringCoeffs& coeffs = key.coeffs;
    const double rate = state.released ? coeffs.releasedRate : coeffs.heldRate;
    const auto modes = std::span(state.modes).first(coeffs.modeCount);
    for (float& sample : out) {
        double sound = 0.0;
        for (std::size_t m = 0; m < modes.size(); ++m) {
            ModeState& mode = modes[m];
            const ModeCoeffs& turn = coeffs.modes[m];
            sound += turn.weight * mode.sin;
            // Turn the mode's point on the unit circle by one sample's phase step.
            const double cos = (mode.cos * turn.cosStep) - (mode.sin * turn.sinStep);
            mode.sin = (mode.sin * turn.cosStep) + (mode.cos * turn.sinStep);
            mode.cos = cos;
        }
        sample += static_cast<float>(state.envelope * sound);
        state.level *= rate;
        state.envelope += (state.level - state.envelope) * coeffs.attackCoeff;
    }
    // Turning by multiplication drifts off the circle by rounding, very slowly: put each mode
    // back on it once a block.
    for (ModeState& mode : modes) {
        const double radius = std::hypot(mode.cos, mode.sin);
        if (radius > 0.0) {
            mode.cos /= radius;
            mode.sin /= radius;
        }
    }
    // Below the threshold the string has died away, held or not: stop it here, before its level
    // decays on into denormals, which are slow on many CPUs.
    if (state.level < coeffs.silenceThreshold && state.envelope < coeffs.silenceThreshold) {
        state.level = 0.0;
        state.envelope = 0.0;
    }
    return key;
}

StringKey adopt(StringKey live, const StringKey& fresh) noexcept {
    live.coeffs = fresh.coeffs;
    return live;
}

bool isSilent(const StringKey& key) noexcept {
    return key.state.level < key.coeffs.silenceThreshold &&
           key.state.envelope < key.coeffs.silenceThreshold;
}

} // namespace pianolab::models
