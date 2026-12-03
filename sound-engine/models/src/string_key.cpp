#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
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
    return engine_core::curveAt(config.decayT60, note);
}

namespace {

constexpr double metresPerMm = 1e-3;
constexpr double pascalsPerGpa = 1e9;

/// What sets MIDI `note`'s string's pitch and stiffness, in SI units.
struct StringPhysics {
    double length = 1.0;       ///< m
    double mu = 1.0;           ///< kg/m
    double bendingForce = 0.0; ///< pi^3 E d^4 / (64 L^2): B times the tension, in N
};

StringPhysics stringPhysics(const StringConfig& config, int note) noexcept {
    using std::numbers::pi;
    const double length = engine_core::curveAt(config.length, note) * metresPerMm;
    const double core = engine_core::curveAt(config.coreDiameter, note) * metresPerMm;
    const double modulus = engine_core::curveAt(config.youngsModulus, note) * pascalsPerGpa;
    double mu = steelDensity * pi * core * core / 4.0;
    if (std::cmp_less(note - engine_core::lowestNote, config.woundStrings)) {
        const double winding = engine_core::curveAt(config.windingDiameter, note) * metresPerMm;
        mu += copperDensity * pi * pi * winding * (core + winding) / 4.0;
    }
    const double core2 = core * core;
    return {.length = length,
            .mu = mu,
            .bendingForce = pi * pi * pi * modulus * core2 * core2 / (64.0 * length * length)};
}

/// The string's own B (before the `inharmonicity` scale) and its tension, tuned to `pitch`.
///
/// B = F / T, with F the bending force, and T = 4 mu L^2 f0^2 with f0^2 = pitch^2 / (1 + B). So
/// B = c (1 + B), with c = F / (4 mu L^2 pitch^2): B = c / (1 - c). c is capped where B reaches
/// `maxStringInharmonicity`, which also keeps the tension positive.
struct Tuned {
    double b = 0.0;
    double tension = 0.0;
};

Tuned tuned(const StringConfig& config, int note, double pitch) noexcept {
    const StringPhysics string = stringPhysics(config, note);
    const double flexible = 4.0 * string.mu * string.length * string.length * pitch * pitch;
    constexpr double maxC = maxStringInharmonicity / (1.0 + maxStringInharmonicity);
    const double c = flexible > 0.0 ? std::min(string.bendingForce / flexible, maxC) : maxC;
    const double b = c / (1.0 - c);
    return {.b = b, .tension = flexible / (1.0 + b)};
}

} // namespace

double linearDensity(const StringConfig& config, int note) noexcept {
    return stringPhysics(config, note).mu;
}

double tension(const StringConfig& config, int note, double pitch) noexcept {
    return tuned(config, note, pitch).tension;
}

double inharmonicity(const StringConfig& config, int note, double pitch) noexcept {
    return config.inharmonicity * tuned(config, note, pitch).b;
}

double partialRatio(int number, double b) noexcept {
    const double n = number;
    return n * std::sqrt((1.0 + (b * n * n)) / (1.0 + b));
}

std::size_t partialCount(std::size_t detail, double frequency, double b,
                         double sampleRate) noexcept {
    // The partials only rise with their number, so they're counted up to the first at or above
    // the Nyquist frequency.
    std::size_t count = 0;
    while (count < detail &&
           frequency * partialRatio(static_cast<int>(count) + 1, b) < sampleRate / 2.0) {
        ++count;
    }
    return count;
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
///
/// It takes the partials as harmonic. A stiff string's waveform never quite repeats, as its
/// partials drift apart in phase, so its level is set by the peak they make in step, as a strike
/// starts them.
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
    const double b = inharmonicity(*config, note, frequency);
    const std::size_t modeCount = partialCount(config->detail, frequency, b, sampleRate);
    // How many times the key's pitch each partial sounds at.
    std::array<double, maxModes> ratios{};
    for (std::size_t n = 0; n < modeCount; ++n) {
        ratios.at(n) = partialRatio(static_cast<int>(n) + 1, b);
    }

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
        strengths.at(n) = partialStrength(position, contact, number, ratios.at(n) * frequency);
    }
    // Scaled together so the string's waveform peaks at 1 (its level), as a lone sine does.
    const double peak = wavePeak(std::span(strengths).first(modeCount));

    // Each partial decays at sigma = b1 + b3 omega^2 (per second, in amplitude): the loss of the
    // string PDE of Chaigne and Askenfelt (JASA 95, 1994), whose damping terms are -2 b1 dy/dt
    // and +2 b3 d3y/dt3. The fundamental keeps the string's own decay, so a partial decays faster
    // than the string's level by b3 (omega_n^2 - omega_1^2); b3 comes from `partialLossT60`, the
    // T60 that loss alone gives a partial at 10 kHz.
    const double sixtyDecibels = std::log(1000.0);
    const double tenKilohertz = 2.0 * std::numbers::pi * 10'000.0;
    const double b3 = sixtyDecibels / (config->partialLossT60 * tenKilohertz * tenKilohertz);
    const double stringHeld = sixtyDecibels / held;
    const double damper = sixtyDecibels / config->releaseT60;
    // Once released, a damped partial dies at the damper's pace, or its own if that's faster.
    const auto releasedRate = [&](double own) { return damped ? std::max(own, damper) : own; };
    const double fundamental = 2.0 * std::numbers::pi * frequency;
    const auto factor = [&](double extra, double samples) {
        return static_cast<float>(std::exp(-extra * samples / sampleRate));
    };
    for (std::size_t n = 0; n < modeCount; ++n) {
        const double omega = ratios.at(n) * fundamental;
        const double step = omega / sampleRate;
        const double ownHeld = stringHeld + (b3 * ((omega * omega) - (fundamental * fundamental)));
        const double extraHeld = ownHeld - stringHeld;
        const double extraReleased = releasedRate(ownHeld) - releasedRate(stringHeld);
        coeffs.modes.at(n) = {
            .cosStep = static_cast<float>(std::cos(step)),
            .sinStep = static_cast<float>(std::sin(step)),
            .weight = static_cast<float>(peak > 0.0 ? strengths.at(n) / peak : 0.0),
            .heldDecay = factor(extraHeld, 1.0),
            .releasedDecay = factor(extraReleased, 1.0),
            .heldChunkDecay = factor(extraHeld, static_cast<double>(chunkSize)),
            .releasedChunkDecay = factor(extraReleased, static_cast<double>(chunkSize))};
        if (coeffs.modes.at(n).releasedDecay != coeffs.modes.at(n).heldDecay) {
            coeffs.releaseChangesDecay = true;
        }
    }
    return {.coeffs = coeffs, .state = {}};
}

StringKey strike(StringKey key, float velocity) noexcept {
    StringState& state = key.state;
    // A ringing mode grows back to full size over the samples to the `regrowthChunks`th boundary
    // from here, smoothly, as the hammer excites it again.
    const auto samples =
        static_cast<float>((chunkSize - state.sinceTrued) + ((regrowthChunks - 1) * chunkSize));
    for (std::size_t n = 0; n < std::max(key.coeffs.renderedModes, state.soundingModes); ++n) {
        ModeState& mode = state.modes.at(n);
        const float radius = std::hypot(mode.cos, mode.sin);
        if (n >= state.soundingModes || radius <= 0.0F) {
            // Not sounding until now: start its waveform at zero, so it doesn't jump in.
            mode.cos = 1.0F;
            mode.sin = 0.0F;
            mode.growth = 1.0F;
        } else {
            mode.growth = std::pow(1.0F / radius, 1.0F / samples);
        }
        mode.radius = 1.0F;
        // Beyond the settings' modes this is 0: the partial stops.
        mode.weight = key.coeffs.modes.at(n).weight;
    }
    state.soundingModes = key.coeffs.renderedModes;
    state.growing = regrowthChunks;
    state.level = static_cast<double>(velocity) * key.coeffs.gain;
    state.released = false;
    return key;
}

StringKey release(StringKey key) noexcept {
    if (!key.state.released) {
        key.state.released = true;
        key.state.decayChanged = key.state.decayChanged || key.coeffs.releaseChangesDecay;
    }
    return key;
}

StringKey lift(StringKey key) noexcept {
    if (key.state.released) {
        key.state.released = false;
        key.state.decayChanged = key.state.decayChanged || key.coeffs.releaseChangesDecay;
    }
    return key;
}

namespace {

/// Below this a mode is silent beyond hearing (-120 dB under the string's level): it stops
/// here, before it decays on into denormals, which are slow on many CPUs.
constexpr float silentRadius = 1e-6F;

/// At a `chunkSize` boundary: puts each mode's point back on its circle, since turning by
/// multiplication drifts off it by rounding, slowly. The circle's radius is where the mode's
/// decay has taken it over the last `chunkSize` samples; full size once it has grown back after
/// a strike; or wherever it is while growing, or when its decay changed between boundaries.
void trueUp(StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes) noexcept {
    const bool grown = state.growing == 1;
    for (std::size_t n = 0; n < modes.size(); ++n) {
        ModeState& mode = modes[n];
        const float now = std::hypot(mode.cos, mode.sin);
        if (grown) {
            mode.radius = 1.0F;
        } else if (state.growing > 0 || state.decayChanged) {
            mode.radius = now;
        } else {
            const ModeCoeffs& turn = coeffs.modes[n];
            mode.radius *= state.released ? turn.releasedChunkDecay : turn.heldChunkDecay;
        }
        if (mode.radius < silentRadius || now <= 0.0F) {
            mode.radius = 0.0F;
            mode.cos = 0.0F;
            mode.sin = 0.0F;
        } else {
            mode.cos *= mode.radius / now;
            mode.sin *= mode.radius / now;
        }
    }
    state.growing = state.growing > 0 ? state.growing - 1 : 0;
    state.decayChanged = false;
    state.sinceTrued = 0;
}

} // namespace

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
    // and that's when the modes are put back on their circles (see `trueUp`). So the sound doesn't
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
                const ModeState& mode = modes[group + lane];
                const ModeCoeffs& turn = coeffs.modes[group + lane];
                // Each step also shrinks the point by the mode's decay, or grows it back after a
                // strike: the same all chunk long.
                const float scale = state.growing > 0 ? mode.growth
                                    : state.released  ? turn.releasedDecay
                                                      : turn.heldDecay;
                cos[lane] = mode.cos;
                sin[lane] = mode.sin;
                cosStep[lane] = turn.cosStep * scale;
                sinStep[lane] = turn.sinStep * scale;
                weight[lane] = mode.weight;
            }
            for (std::size_t i = 0; i < chunk.size(); ++i) {
                float sum = 0.0F;
                for (std::size_t lane = 0; lane < modeLanes; ++lane) {
                    sum += weight[lane] * sin[lane];
                }
                // Turn each mode's point by one sample's phase step.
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
            trueUp(state, coeffs, modes);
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
        live.coeffs.modes.at(n) = before.modes.at(n);
        live.coeffs.modes.at(n).weight = 0.0F; // stops at the next strike
    }
    // If the modes' decay changed, it did so partway to the next boundary.
    for (std::size_t n = 0; n < live.state.soundingModes; ++n) {
        const ModeCoeffs& was = before.modes.at(n);
        const ModeCoeffs& now = live.coeffs.modes.at(n);
        if (was.heldDecay != now.heldDecay || was.releasedDecay != now.releasedDecay) {
            live.state.decayChanged = true;
        }
    }
    return live;
}

bool isSilent(const StringKey& key) noexcept {
    return key.state.level < key.coeffs.silenceThreshold &&
           key.state.envelope < key.coeffs.silenceThreshold;
}

} // namespace pianolab::models
