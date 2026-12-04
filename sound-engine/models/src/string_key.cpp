#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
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

namespace {

constexpr double metresPerMm = 1e-3;
constexpr double pascalsPerGpa = 1e9;

/// What sets MIDI `note`'s string's pitch, stiffness and losses, in SI units.
struct StringPhysics {
    double length = 1.0;       ///< m
    double mu = 1.0;           ///< kg/m
    double diameter = 0.0;     ///< outside, the winding included, in m
    double bending = 0.0;      ///< the core's bending stiffness E I = E pi d^4 / 64, in N m^2
    double bendingForce = 0.0; ///< pi^2 E I / L^2 = pi^3 E d^4 / (64 L^2): B times the tension, N
};

StringPhysics stringPhysics(const StringConfig& config, int note) noexcept {
    using std::numbers::pi;
    const double length = engine_core::curveAt(config.length, note) * metresPerMm;
    const double core = engine_core::curveAt(config.coreDiameter, note) * metresPerMm;
    const double modulus = engine_core::curveAt(config.youngsModulus, note) * pascalsPerGpa;
    double mu = steelDensity * pi * core * core / 4.0;
    double diameter = core;
    if (std::cmp_less(note - engine_core::lowestNote, config.woundStrings)) {
        const double winding = engine_core::curveAt(config.windingDiameter, note) * metresPerMm;
        mu += copperDensity * pi * pi * winding * (core + winding) / 4.0;
        diameter += 2.0 * winding;
    }
    const double core2 = core * core;
    const double bending = modulus * pi * core2 * core2 / 64.0;
    return {.length = length,
            .mu = mu,
            .diameter = diameter,
            .bending = bending,
            .bendingForce = pi * pi * bending / (length * length)};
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

namespace {

/// The decay rate, in nepers per second, of mode `number`, sounding at `frequency` hertz, on
/// `string` held at `stringTension` newtons (see `decayRate`).
double modeDecayRate(const StringPhysics& string, double stringTension, int number,
                     double frequency) noexcept {
    using std::numbers::pi;
    const double bridge = stringTension / (string.length * bridgeImpedance);
    const double drag =
        (2.0 * pi * airViscosity) +
        (2.0 * pi * string.diameter * std::sqrt(pi * airViscosity * airDensity * frequency));
    const double air = drag / (2.0 * pi * string.mu * frequency);
    // Bending's share of the mode's stiffness: E I k^2 / (T + E I k^2), k = n pi / L, which is
    // B n^2 / (1 + B n^2) with the string's own B.
    const double n = number;
    const double bent = string.bendingForce * n * n / stringTension;
    const double viscoelastic = viscoelasticLossAngle * bent / (1.0 + bent);
    return bridge + (pi * frequency * (air + viscoelastic + thermoelasticLoss));
}

} // namespace

double decayRate(const StringConfig& config, int note, double pitch, int number) noexcept {
    const double b = inharmonicity(config, note, pitch);
    return modeDecayRate(stringPhysics(config, note), tension(config, note, pitch), number,
                         pitch * partialRatio(number, b));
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

/// The most substeps a sample the strike takes, however stiff the felt.
constexpr std::size_t maxSubsteps = 256;

/// How far the stiffest contact may turn in one substep, in radians: well inside the 2 at which
/// the felt's force, updated a step at a time, would start feeding the strike energy.
constexpr double maxContactTurn = 0.25;

/// The longest the hammer is followed after a strike, in seconds.
constexpr double maxFlight = 0.05;

/// Below this share of the silence threshold a mode is silent beyond hearing: it stops here,
/// before it decays on into denormals, which are slow on many CPUs.
constexpr double silentModeShare = 1e-3;

/// How many substeps a sample the strike needs to stay stable, at `sampleRate`. The stiffest
/// contact is at the fastest hammer's deepest squash, which is deepest against a string that
/// doesn't give: x = ((p + 1) m v^2 / (2 K))^(1 / (p + 1)), where the felt's stiffness is
/// p K x^(p - 1). It works between the hammer's mass and the string's at the strike point, which
/// gets all the modes' pushes at once: 1 / m + sum of 2 shape^2 / (mu L).
std::size_t strikeSubsteps(const Hammer& hammer, double speed, double stringGive,
                           double sampleRate) noexcept {
    const double p = hammer.exponent;
    const double squash = std::pow(
        (p + 1.0) * hammer.mass * speed * speed / (2.0 * hammer.stiffness), 1.0 / (p + 1.0));
    const double felt = p * hammer.stiffness * std::pow(squash, p - 1.0);
    const double turn = std::sqrt(felt * ((1.0 / hammer.mass) + stringGive)) / sampleRate;
    const double substeps = std::ceil(turn / maxContactTurn);
    return std::clamp(static_cast<std::size_t>(substeps), std::size_t{1}, maxSubsteps);
}

/// `key` struck by a hammer flying at `speed` metres per second (see `strike`).
StringKey strikeAt(StringKey key, double speed) noexcept {
    StringState& state = key.state;
    const std::size_t modes = std::max(key.coeffs.renderedModes, state.soundingModes);
    double where = 0.0;
    for (std::size_t n = 0; n < modes; ++n) {
        ModeState& mode = state.modes.at(n);
        mode.weight = key.coeffs.modes.at(n).weight;
        if (n >= state.soundingModes || mode.weight == 0.0F) {
            // Not sounding until now, or no longer in the settings: it starts from rest.
            mode = {.cos = 0.0F, .sin = 0.0F, .radius = 0.0F, .weight = mode.weight};
        }
        where += key.coeffs.strikeModes.at(n).shape * static_cast<double>(mode.sin);
    }
    state.soundingModes = key.coeffs.renderedModes;
    // The hammer starts just touching the string, wherever it is.
    state.hammer = {.position = where,
                    .speed = speed,
                    .force = 0.0,
                    .samples = 0,
                    .flying = key.coeffs.modeCount > 0};
    state.released = false;
    return key;
}

/// The peak of `key` struck by the fastest hammer its touch throws: while the hammer touches it,
/// and ringing freely over the `window` samples after it leaves.
double strikePeak(StringKey key, std::size_t window) noexcept {
    key = strikeAt(key, topSpeed(key.coeffs.hammer.touch));
    std::array<float, chunkSize> block{};
    double peak = 0.0;
    std::size_t after = 0;
    while (after < window) {
        if (!key.state.hammer.flying) {
            after += chunkSize;
        }
        block.fill(0.0F);
        key = renderAdd(key, block);
        for (const float sample : block) {
            peak = std::max(peak, static_cast<double>(std::abs(sample)));
        }
    }
    return peak;
}

} // namespace

StringKey makeStringKey(int note, double frequency, const engine_core::Valid<StringConfig>& config,
                        const engine_core::Valid<HammerConfig>& hammer,
                        const engine_core::Valid<TouchConfig>& touch, double sampleRate) noexcept {
    using std::numbers::pi;
    const bool damped = std::cmp_less_equal(note, config->highestDamper);
    const double b = inharmonicity(*config, note, frequency);
    const std::size_t modeCount = partialCount(config->detail, frequency, b, sampleRate);
    const StringPhysics string = stringPhysics(*config, note);
    const double stringTension = tension(*config, note, frequency);
    const double position = strikePosition(*hammer, note);
    const Hammer struck = hammerFor(*hammer, note);

    StringCoeffs coeffs{
        .modes = {},
        .strikeModes = {},
        .hammer = {},
        .modeCount = modeCount,
        .renderedModes = (modeCount + modeLanes - 1) / modeLanes * modeLanes,
        .releaseChangesDecay = false,
        .silenceThreshold = config->silenceThreshold,
    };

    const double damper = std::log(1000.0) / config->releaseT60;
    const double fundamental = 2.0 * pi * frequency;
    const auto factor = [&](double rate, double samples) {
        return static_cast<float>(std::exp(-rate * samples / sampleRate));
    };

    // The string's give at the strike point, for the substeps.
    const double modalMass = string.mu * string.length / 2.0;
    double stringGive = 0.0;
    for (std::size_t n = 0; n < modeCount; ++n) {
        const double shape = std::sin(static_cast<double>(n + 1) * pi * position);
        stringGive += shape * shape / modalMass;
    }
    const std::size_t substeps = strikeSubsteps(struck, topSpeed(*touch), stringGive, sampleRate);
    const double step = 1.0 / (sampleRate * static_cast<double>(substeps));
    coeffs.hammer = {.mass = struck.mass,
                     .stiffness = struck.stiffness,
                     .exponent = struck.exponent,
                     .substeps = substeps,
                     .step = step,
                     .maxSamples = static_cast<std::size_t>(maxFlight * sampleRate),
                     .touch = *touch};

    for (std::size_t n = 0; n < modeCount; ++n) {
        const double number = static_cast<double>(n) + 1.0;
        const double omega = partialRatio(static_cast<int>(n) + 1, b) * fundamental;
        const double heldRate =
            modeDecayRate(string, stringTension, static_cast<int>(n) + 1, omega / (2.0 * pi));
        // Once released, a damped partial dies at the damper's pace, or its own if that's faster.
        const double releasedRate = damped ? std::max(heldRate, damper) : heldRate;
        const double turn = omega / sampleRate;
        // The bridge force per metre of the mode: the tension times its slope at the bridge, the
        // far end from the hammer (whose strike position is measured from the near end), which
        // is n pi / L, alternating in sign as sin(n pi x / L) ends rising or falling. Scaled to
        // the key's gain below.
        const double bridgeSide = n % 2 == 0 ? 1.0 : -1.0;
        coeffs.modes.at(n) = {
            .cosStep = static_cast<float>(std::cos(turn)),
            .sinStep = static_cast<float>(std::sin(turn)),
            .weight = static_cast<float>(bridgeSide * stringTension * number * pi / string.length),
            .heldDecay = factor(heldRate, 1.0),
            .releasedDecay = factor(releasedRate, 1.0),
            .heldChunkDecay = factor(heldRate, static_cast<double>(chunkSize)),
            .releasedChunkDecay = factor(releasedRate, static_cast<double>(chunkSize))};
        if (releasedRate != heldRate) {
            coeffs.releaseChangesDecay = true;
        }
        // A pinned stiff string's modes are still sines, so the hammer pushes mode n as its shape
        // at the strike point allows: a push of F dt starts it ringing as 2 shape F dt / (mu L
        // omega) sin(omega t).
        const double shape = std::sin(number * pi * position);
        const double decay = std::exp(-heldRate * step);
        coeffs.strikeModes.at(n) = {.shape = shape,
                                    .push = shape / (modalMass * omega),
                                    .cosStep = decay * std::cos(omega * step),
                                    .sinStep = decay * std::sin(omega * step)};
    }

    // Scaled so the touch's fastest hammer makes the key peak at its gain: while it touches the
    // string, and ringing over the two periods of the fundamental after it leaves.
    StringKey key{.coeffs = coeffs, .state = {}};
    const auto window = static_cast<std::size_t>(2.0 * sampleRate / frequency);
    const double peak = modeCount > 0 ? strikePeak(key, window) : 0.0;
    const double scale = peak > 0.0 ? config->gain / peak : 0.0;
    for (std::size_t n = 0; n < modeCount; ++n) {
        key.coeffs.modes.at(n).weight = static_cast<float>(key.coeffs.modes.at(n).weight * scale);
    }
    return key;
}

StringKey strike(StringKey key, float velocity) noexcept {
    const double speed = hammerSpeed(key.coeffs.hammer.touch, velocity);
    return strikeAt(key, speed);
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

/// The most the modes `modes` can sound at: their sizes times their weights.
double loudnessOf(std::span<const ModeState> modes) noexcept {
    double sum = 0.0;
    for (const ModeState& mode : modes) {
        sum += std::abs(static_cast<double>(mode.weight)) *
               static_cast<double>(std::hypot(mode.cos, mode.sin));
    }
    return sum;
}

/// At a `chunkSize` boundary: puts each mode's point back on its circle, since turning by
/// multiplication drifts off it by rounding, slowly. The circle's radius is where the mode's
/// decay has taken it over the last `chunkSize` samples, or wherever it is when the hammer, a
/// release or new settings changed it between boundaries.
void trueUp(StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes) noexcept {
    const double silent = coeffs.silenceThreshold * silentModeShare;
    double loudness = 0.0;
    for (std::size_t n = 0; n < modes.size(); ++n) {
        ModeState& mode = modes[n];
        const float now = std::hypot(mode.cos, mode.sin);
        if (state.decayChanged) {
            mode.radius = now;
        } else {
            const ModeCoeffs& turn = coeffs.modes[n];
            mode.radius *= state.released ? turn.releasedChunkDecay : turn.heldChunkDecay;
        }
        const double heard = std::abs(static_cast<double>(mode.weight)) * mode.radius;
        if (heard < silent || now <= 0.0F) {
            mode.radius = 0.0F;
            mode.cos = 0.0F;
            mode.sin = 0.0F;
        } else {
            mode.cos *= mode.radius / now;
            mode.sin *= mode.radius / now;
            loudness += heard;
        }
    }
    // Below the threshold the string has died away, held or not: it stops here, so it falls
    // silent and isn't rendered again until it's struck.
    if (loudness < coeffs.silenceThreshold && !state.hammer.flying) {
        for (ModeState& mode : modes) {
            mode.radius = 0.0F;
            mode.cos = 0.0F;
            mode.sin = 0.0F;
        }
        loudness = 0.0;
    }
    state.loudness = loudness;
    state.decayChanged = false;
    state.sinceTrued = 0;
}

/// Renders `out` while the hammer flies, sample by sample, and returns how many samples it
/// rendered: all of them, or up to the one after which the hammer left.
///
/// Each substep is a half push, a move and a half push (a leapfrog, which keeps the energy the
/// felt and the string trade from drifting): the felt's force F = K x^p pushes each mode as its
/// shape allows and slows the hammer for half the substep; the modes turn and the hammer moves;
/// the force is worked out again from the felt's new compression x, the hammer's position less the
/// string's at the strike point, and pushes for the other half. The hammer has left once it's no
/// longer squashing the felt and is moving back, or after `HammerCoeffs::maxSamples`.
///
/// The modes are worked in double precision within a sample and kept in single between samples,
/// as the rest of the time, so the sound doesn't depend on where the blocks split.
std::size_t renderStrike(StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes,
                         std::span<float> out) noexcept {
    const HammerCoeffs& felt = coeffs.hammer;
    const double half = felt.step / 2.0;
    HammerState& hammer = state.hammer;
    std::array<double, maxModes> real{};
    std::array<double, maxModes> imag{};
    const auto push = [&](double impulse) {
        for (std::size_t n = 0; n < modes.size(); ++n) {
            real.at(n) += coeffs.strikeModes.at(n).push * impulse;
        }
        hammer.speed -= impulse / felt.mass;
    };
    std::size_t rendered = 0;
    while (rendered < out.size() && hammer.flying) {
        float sum = 0.0F;
        for (std::size_t n = 0; n < modes.size(); ++n) {
            real.at(n) = modes[n].cos;
            imag.at(n) = modes[n].sin;
            sum += modes[n].weight * modes[n].sin;
        }
        out[rendered] += sum;
        double squash = 0.0;
        for (std::size_t s = 0; s < felt.substeps; ++s) {
            push(hammer.force * half);
            double where = 0.0;
            for (std::size_t n = 0; n < modes.size(); ++n) {
                const StrikeModeCoeffs& mode = coeffs.strikeModes.at(n);
                const double turned = (real.at(n) * mode.cosStep) - (imag.at(n) * mode.sinStep);
                imag.at(n) = (imag.at(n) * mode.cosStep) + (real.at(n) * mode.sinStep);
                real.at(n) = turned;
                where += mode.shape * imag.at(n);
            }
            hammer.position += hammer.speed * felt.step;
            squash = hammer.position - where;
            hammer.force = squash > 0.0 ? felt.stiffness * std::pow(squash, felt.exponent) : 0.0;
            push(hammer.force * half);
        }
        for (std::size_t n = 0; n < modes.size(); ++n) {
            modes[n].cos = static_cast<float>(real.at(n));
            modes[n].sin = static_cast<float>(imag.at(n));
        }
        ++rendered;
        ++hammer.samples;
        if ((squash <= 0.0 && hammer.speed <= 0.0) || hammer.samples >= felt.maxSamples) {
            hammer.flying = false;
            hammer.force = 0.0;
        }
    }
    state.decayChanged = true;
    if (!hammer.flying) {
        state.loudness = loudnessOf(modes);
    }
    return rendered;
}

/// Renders `chunk`, all within one `chunkSize` stretch, while the hammer is off the string.
///
/// The modes are summed one group of `modeLanes` modes at a time. A group's modes don't depend on
/// each other, so the CPU turns them all at once, instead of waiting on each step of one mode
/// before the next.
void renderFree(const StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes,
                std::span<float> chunk) noexcept {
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
            // Each step also shrinks the point by the mode's decay.
            const float scale = state.released ? turn.releasedDecay : turn.heldDecay;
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
        chunk[i] += sound[i];
    }
}

} // namespace

StringKey renderAdd(StringKey key, std::span<float> out) noexcept {
    // Mutation on purpose: this is the per-sample hot loop, so it updates a local copy of the
    // state in place and returns it at the end.
    StringState& state = key.state;
    const StringCoeffs& coeffs = key.coeffs;
    const auto modes = std::span(state.modes).first(state.soundingModes);

    // Chunks end every `chunkSize` samples of the string's own count, wherever the blocks split,
    // and that's when the modes are put back on their circles (see `trueUp`). So the sound doesn't
    // depend on how it's cut into blocks: a live render and an offline one match sample for
    // sample.
    for (std::size_t start = 0; start < out.size();) {
        const std::size_t length = std::min(chunkSize - state.sinceTrued, out.size() - start);
        auto chunk = out.subspan(start, length);
        start += length;
        state.sinceTrued += length;
        if (state.hammer.flying) {
            chunk = chunk.subspan(renderStrike(state, coeffs, modes, chunk));
        }
        renderFree(state, coeffs, modes, chunk);
        if (state.sinceTrued == chunkSize) {
            trueUp(state, coeffs, modes);
        }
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
        // Its turn over a substep, rescaled to the new settings' substep, so a hammer still on
        // the string turns it at its own rate.
        StrikeModeCoeffs kept = before.strikeModes.at(n);
        const double steps = fresh.coeffs.hammer.step / before.hammer.step;
        const double angle = std::atan2(kept.sinStep, kept.cosStep) * steps;
        const double shrink = std::pow(std::hypot(kept.cosStep, kept.sinStep), steps);
        kept.cosStep = shrink * std::cos(angle);
        kept.sinStep = shrink * std::sin(angle);
        live.coeffs.strikeModes.at(n) = kept;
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
    return !key.state.hammer.flying && key.state.loudness < key.coeffs.silenceThreshold;
}

} // namespace pianolab::models
