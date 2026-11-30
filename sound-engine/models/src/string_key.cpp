#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <bit>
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
    return alongKeyboard(config.decayT60Low, config.decayT60High, note);
}

std::size_t partialCount(std::size_t detail, double frequency, double sampleRate) noexcept {
    // Partial n sounds at n times the fundamental: the ones below the Nyquist frequency are
    // those with n < nyquist / frequency.
    const double below = std::ceil(sampleRate / 2.0 / frequency) - 1.0;
    return std::min(detail, static_cast<std::size_t>(std::max(below, 0.0)));
}

namespace {

/// The factor a level is multiplied by each sample to fall 60 dB in `t60Seconds`.
double t60Rate(double t60Seconds, double sampleRate) noexcept {
    return 1.0 - t60Coeff(t60Seconds, sampleRate);
}

/// The highest peak of one period of the waveform the partials `weights` make together, all
/// starting at phase 0 as a strike starts them. Sampled at 64 points per period of the highest
/// partial (a power of two, so every partial steps through one sine table), which finds the peak
/// to within about 0.2%.
double wavePeak(std::span<const double> weights) noexcept {
    constexpr std::size_t pointsPerPartial = 64;
    constexpr std::size_t maxPoints = maxModes * pointsPerPartial;
    const std::size_t points =
        std::bit_ceil(std::max<std::size_t>(weights.size(), 1) * pointsPerPartial);
    std::array<double, maxPoints> sine{};
    for (std::size_t k = 0; k < points; ++k) {
        sine.at(k) =
            std::sin(2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(points));
    }
    double peak = 0.0;
    for (std::size_t k = 0; k < points; ++k) {
        double sum = 0.0;
        for (std::size_t n = 0; n < weights.size(); ++n) {
            // Partial n + 1 turns n + 1 times as fast as the fundamental.
            sum += weights[n] * sine.at(((n + 1) * k) & (points - 1));
        }
        peak = std::max(peak, std::abs(sum));
    }
    return peak;
}

} // namespace

StringKey makeStringKey(int note, double frequency, const engine_core::Valid<StringConfig>& config,
                        const engine_core::Valid<HammerConfig>& hammer,
                        double sampleRate) noexcept {
    const double held = decayT60(*config, note);
    const bool damped = std::cmp_less_equal(note, config->highestDamper);
    // Once released, a damped string dies at the damper's pace, or its own if that's faster.
    const double released = damped ? std::min(held, config->releaseT60) : held;
    const std::size_t modeCount = partialCount(config->detail, frequency, sampleRate);

    StringCoeffs coeffs{
        .modes = {},
        .modeCount = modeCount,
        .renderedModes = (modeCount + modeLanes - 1) / modeLanes * modeLanes,
        .gain = config->gain,
        .attackCoeff = t60Coeff(config->attackT60, sampleRate),
        .heldRate = t60Rate(held, sampleRate),
        .releasedRate = t60Rate(released, sampleRate),
        .silenceThreshold = config->silenceThreshold,
    };

    // How strongly the hammer starts each partial.
    const double position = strikePosition(*hammer, note);
    const double contact = contactTime(*hammer, note);
    std::array<double, maxModes> strengths{};
    for (std::size_t n = 0; n < modeCount; ++n) {
        const int number = static_cast<int>(n) + 1;
        strengths.at(n) = partialStrength(position, contact, number, number * frequency);
    }
    // Scaled together so the string's waveform peaks at 1 (its level), as a lone sine does.
    const double peak = wavePeak(std::span(strengths).first(modeCount));
    for (std::size_t n = 0; n < modeCount; ++n) {
        const double step =
            2.0 * std::numbers::pi * static_cast<double>(n + 1) * frequency / sampleRate;
        coeffs.modes.at(n) = {.cosStep = static_cast<float>(std::cos(step)),
                              .sinStep = static_cast<float>(std::sin(step)),
                              .weight =
                                  static_cast<float>(peak > 0.0 ? strengths.at(n) / peak : 0.0)};
    }
    return {.coeffs = coeffs, .state = {}};
}

StringKey strike(StringKey key, float velocity) noexcept {
    StringState& state = key.state;
    for (std::size_t n = 0; n < std::max(key.coeffs.renderedModes, state.soundingModes); ++n) {
        ModeState& mode = state.modes.at(n);
        if (n >= state.soundingModes) {
            // Not sounding until now: start its waveform at zero, so it doesn't jump in.
            mode.cos = 1.0F;
            mode.sin = 0.0F;
        }
        // Beyond the settings' modes this is 0: the partial stops.
        mode.weight = key.coeffs.modes.at(n).weight;
    }
    state.soundingModes = key.coeffs.renderedModes;
    state.level = static_cast<double>(velocity) * key.coeffs.gain;
    state.released = false;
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
    const auto modes = std::span(state.modes).first(state.soundingModes);

    // The modes are summed into `sound` a chunk of samples at a time, one group of `modeLanes`
    // modes at a time. A group's modes don't depend on each other, so the CPU turns them all at
    // once, instead of waiting on each step of one mode before the next.
    //
    // Chunks end every `chunkSize` samples of the string's own count, wherever the blocks split,
    // and that's when the modes are put back on the unit circle (see below). So the sound doesn't
    // depend on how it's cut into blocks: a live render and an offline one match sample for
    // sample.
    for (std::size_t start = 0; start < out.size();) {
        const std::size_t length = std::min(chunkSize - state.sinceTrued, out.size() - start);
        const auto chunk = out.subspan(start, length);
        start += length;
        std::array<float, chunkSize> sound{};
        for (std::size_t group = 0; group < modes.size(); group += modeLanes) {
            std::array<float, modeLanes> cos{};
            std::array<float, modeLanes> sin{};
            std::array<float, modeLanes> cosStep{};
            std::array<float, modeLanes> sinStep{};
            std::array<float, modeLanes> weight{};
            for (std::size_t lane = 0; lane < modeLanes; ++lane) {
                cos[lane] = modes[group + lane].cos;
                sin[lane] = modes[group + lane].sin;
                cosStep[lane] = coeffs.modes[group + lane].cosStep;
                sinStep[lane] = coeffs.modes[group + lane].sinStep;
                weight[lane] = modes[group + lane].weight;
            }
            for (std::size_t i = 0; i < chunk.size(); ++i) {
                float sum = 0.0F;
                for (std::size_t lane = 0; lane < modeLanes; ++lane) {
                    sum += weight[lane] * sin[lane];
                }
                // Turn each mode's point on the unit circle by one sample's phase step.
                std::array<float, modeLanes> turned{};
                for (std::size_t lane = 0; lane < modeLanes; ++lane) {
                    turned[lane] = (cos[lane] * cosStep[lane]) - (sin[lane] * sinStep[lane]);
                    sin[lane] = (sin[lane] * cosStep[lane]) + (cos[lane] * sinStep[lane]);
                }
                cos = turned;
                sound[i] += sum;
            }
            for (std::size_t lane = 0; lane < modeLanes; ++lane) {
                modes[group + lane].cos = cos[lane];
                modes[group + lane].sin = sin[lane];
            }
        }
        for (std::size_t i = 0; i < chunk.size(); ++i) {
            chunk[i] += static_cast<float>(state.envelope * static_cast<double>(sound[i]));
            state.level *= rate;
            state.envelope += (state.level - state.envelope) * coeffs.attackCoeff;
        }
        state.sinceTrued += length;
        if (state.sinceTrued == chunkSize) {
            // Turning by multiplication drifts off the circle by rounding, slowly: put each mode
            // back on it.
            for (ModeState& mode : modes) {
                const float radius = std::hypot(mode.cos, mode.sin);
                if (radius > 0.0F) {
                    mode.cos /= radius;
                    mode.sin /= radius;
                }
            }
            state.sinceTrued = 0;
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
    const StringCoeffs before = live.coeffs;
    live.coeffs = fresh.coeffs;
    // A partial still sounding that the new settings don't have (a new tuning put it at or above
    // the Nyquist frequency) keeps turning as it did until the next strike stops it, rather than
    // freezing where it is.
    for (std::size_t n = fresh.coeffs.modeCount; n < live.state.soundingModes; ++n) {
        live.coeffs.modes.at(n).cosStep = before.modes.at(n).cosStep;
        live.coeffs.modes.at(n).sinStep = before.modes.at(n).sinStep;
    }
    return live;
}

bool isSilent(const StringKey& key) noexcept {
    return key.state.level < key.coeffs.silenceThreshold &&
           key.state.envelope < key.coeffs.silenceThreshold;
}

} // namespace pianolab::models
