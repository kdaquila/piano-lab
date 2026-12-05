#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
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

std::size_t stringCount(const StringConfig& config, int note) noexcept {
    const auto key = static_cast<std::size_t>(note - engine_core::lowestNote);
    if (key < config.singleStrings) {
        return 1;
    }
    return key - config.singleStrings < config.doubleStrings ? 2 : 3;
}

double stringOffset(std::size_t strings, std::size_t index, double detune) noexcept {
    return (static_cast<double>(index) - (static_cast<double>(strings - 1) / 2.0)) * detune;
}

namespace {

using Complex = std::complex<double>;

/// The most a unison mode's share may be, in size: past it, two modes nearly cancel (see
/// `unison`).
constexpr double maxShare = 8.0;

/// A unison's modes in the units the solver uses: each string's free partial d_i, less their
/// average, over the bridge's share b, so the eigenvalues lambda = average + b mu solve
/// 1 = sum m_g / (x_g - mu) over the distinct x_g, m_g strings tuned to each.
struct Scaled {
    std::array<Complex, maxStrings> x{};
    std::array<double, maxStrings> m{};
    std::size_t groups = 0;
};

/// The roots mu of 1 = sum m_g / (x_g - mu), as the eigenvalues of the monic polynomial
/// prod (mu - x_g) + sum m_g prod_{h != g} (mu - x_h), by Durand and Kerner's iteration (all
/// roots at once; it settles even where two coincide, if more slowly).
std::array<Complex, maxStrings> secularRoots(const Scaled& s) noexcept {
    const auto p = [&](Complex mu) {
        Complex all{1.0, 0.0};
        Complex sum{0.0, 0.0};
        for (std::size_t g = 0; g < s.groups; ++g) {
            Complex others{1.0, 0.0};
            for (std::size_t h = 0; h < s.groups; ++h) {
                if (h != g) {
                    others *= mu - s.x.at(h);
                }
            }
            all *= mu - s.x.at(g);
            sum += s.m.at(g) * others;
        }
        return all + sum;
    };
    std::array<Complex, maxStrings> mu{};
    double reach = 1.0;
    for (std::size_t g = 0; g < s.groups; ++g) {
        reach += std::abs(s.x.at(g)) + s.m.at(g);
    }
    const Complex seed{0.4, 0.9};
    Complex start = reach * seed;
    for (std::size_t g = 0; g < s.groups; ++g) {
        mu.at(g) = start;
        start *= seed;
    }
    constexpr int maxRounds = 2000;
    for (int round = 0; round < maxRounds; ++round) {
        double moved = 0.0;
        for (std::size_t i = 0; i < s.groups; ++i) {
            Complex apart{1.0, 0.0};
            for (std::size_t j = 0; j < s.groups; ++j) {
                if (j != i) {
                    apart *= mu.at(i) - mu.at(j);
                }
            }
            if (apart == Complex{}) {
                apart = Complex{1e-12, 0.0};
            }
            const Complex step = p(mu.at(i)) / apart;
            mu.at(i) -= step;
            moved = std::max(moved, std::abs(step));
        }
        if (moved < 1e-15 * reach) {
            break;
        }
    }
    return mu;
}

/// The unison of strings whose free partials are `free` (each -decay + i omega), coupled by the
/// bridge's share `bridge` (see `unison`). Sets `amplification` to the sum of the shares' sizes:
/// 1 at best, large where two modes nearly cancel.
Unison solveUnison(std::span<const Complex> free, double bridge, double& amplification) noexcept {
    using std::numbers::pi;
    const auto strings = static_cast<double>(free.size());
    Complex centre{};
    for (const Complex d : free) {
        centre += d;
    }
    centre /= strings;
    Scaled s;
    for (const Complex d : free) {
        const Complex x = (d - centre) / bridge;
        std::size_t g = 0;
        while (g < s.groups && s.x.at(g) != x) {
            ++g;
        }
        if (g == s.groups) {
            s.x.at(g) = x;
            ++s.groups;
        }
        s.m.at(g) += 1.0;
    }
    Unison result;
    // Moving together, the strings lose the bridge's share once for each string.
    const Complex together = centre - (strings * bridge);
    result.sharedFrequency = together.imag() / (2.0 * pi);
    result.sharedDecayRate = -together.real();
    const auto roots = secularRoots(s);
    amplification = 0.0;
    for (std::size_t e = 0; e < s.groups; ++e) {
        Complex squares{};
        for (std::size_t g = 0; g < s.groups; ++g) {
            const Complex apart = s.x.at(g) - roots.at(e);
            squares += s.m.at(g) / (apart * apart);
        }
        // A push of the strings' average by 1 moves every string by 1, which the left
        // eigenvector m_g / (x_g - mu) takes into this mode as (1 / b) / sum m_g / (x_g - mu)^2;
        // the mode's own share of the average is 1 / (k b) of that, which in these units is:
        const Complex share = 1.0 / (strings * squares);
        if (!std::isfinite(share.real()) || !std::isfinite(share.imag())) {
            amplification = std::numeric_limits<double>::infinity();
            return result;
        }
        amplification += std::abs(share);
        const Complex lambda = centre + (bridge * roots.at(e));
        result.modes.at(e) = {.frequency = lambda.imag() / (2.0 * pi),
                              .decayRate = -lambda.real(),
                              .shareRe = share.real(),
                              .shareIm = share.imag()};
    }
    result.count = s.groups;
    return result;
}

} // namespace

Unison unison(const StringConfig& config, int note, double pitch, int number) noexcept {
    using std::numbers::pi;
    const StringPhysics string = stringPhysics(config, note);
    const double stringTension = tension(config, note, pitch);
    const double b = inharmonicity(config, note, pitch);
    const double bridge = stringTension / (string.length * bridgeImpedance);
    const std::size_t strings = stringCount(config, note);
    const double detune = engine_core::curveAt(config.unisonDetune, note);
    const auto solve = [&](double cents, double& amplification) {
        std::array<Complex, maxStrings> free{};
        for (std::size_t i = 0; i < strings; ++i) {
            const double frequency = pitch * std::exp2(stringOffset(strings, i, cents) / 1200.0) *
                                     partialRatio(number, b);
            const double own = modeDecayRate(string, stringTension, number, frequency) - bridge;
            free.at(i) = {-own, 2.0 * pi * frequency};
        }
        return solveUnison(std::span(free).first(strings), bridge, amplification);
    };
    double amplification = 0.0;
    Unison found = solve(detune, amplification);
    // Near an exceptional point, the least move of the detune that keeps the shares in hand.
    constexpr int maxTries = 400;
    for (int t = 1; t <= maxTries && amplification > maxShare; ++t) {
        // Up 0.5%, down 0.5%, up 1%, down 1%, ...
        const int steps = (t + 1) / 2;
        const double move = 0.005 * static_cast<double>(steps) * (t % 2 == 1 ? 1.0 : -1.0);
        found = solve(detune * (1.0 + move), amplification);
    }
    if (amplification > maxShare) {
        // Never expected: the strings move as one.
        found.count = 1;
        found.modes.at(0) = {.frequency = found.sharedFrequency,
                             .decayRate = found.sharedDecayRate,
                             .shareRe = 1.0,
                             .shareIm = 0.0};
    }
    return found;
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
///
/// The hammer meets the strings' shared motion: each partial's average, the sum of its unison
/// modes, which is taken out of them to be worked on its own while the hammer touches. What's left
/// in the modes is how the strings moved apart before the strike, which rings on meanwhile.
StringKey strikeAt(StringKey key, double speed) noexcept {
    StringState& state = key.state;
    const StringCoeffs& coeffs = key.coeffs;
    const std::size_t modes = std::max(coeffs.renderedModes, state.soundingModes);
    for (std::size_t i = 0; i < modes; ++i) {
        ModeState& mode = state.modes.at(i);
        mode.weight = coeffs.modes.at(i).weight;
        if (i >= state.soundingModes || mode.weight == 0.0F) {
            // Not sounding until now, or no longer in the settings: it starts from rest.
            mode = {.cos = 0.0F, .sin = 0.0F, .radius = 0.0F, .weight = mode.weight};
        }
    }
    state.soundingModes = coeffs.renderedModes;
    const std::size_t strings = coeffs.strings;
    double where = 0.0;
    bool ringing = false;
    for (std::size_t n = 0; n < coeffs.modeCount; ++n) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t e = 0; e < strings; ++e) {
            re += static_cast<double>(state.modes.at((n * strings) + e).cos);
            im += static_cast<double>(state.modes.at((n * strings) + e).sin);
        }
        for (std::size_t e = 0; e < strings; ++e) {
            ModeState& mode = state.modes.at((n * strings) + e);
            const UnisonModeCoeffs& share = coeffs.unisonModes.at((n * strings) + e);
            mode.cos = static_cast<float>(static_cast<double>(mode.cos) -
                                          ((share.shareRe * re) - (share.shareIm * im)));
            mode.sin = static_cast<float>(static_cast<double>(mode.sin) -
                                          ((share.shareRe * im) + (share.shareIm * re)));
            ringing = ringing || mode.cos != 0.0F || mode.sin != 0.0F;
        }
        state.shared.at(n) = {.cos = static_cast<float>(re),
                              .sin = static_cast<float>(im),
                              .radius = 0.0F,
                              .weight = coeffs.modes.at(n * strings).weight};
        where += coeffs.strikeModes.at(n).shape * im;
    }
    state.sharedCount = coeffs.modeCount;
    state.ringingUnderHammer = ringing;
    state.decayChanged = true;
    // The hammer starts just touching the strings, wherever they are.
    state.hammer = {.position = where,
                    .speed = speed,
                    .force = 0.0,
                    .samples = 0,
                    .flying = coeffs.modeCount > 0};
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
    const std::size_t strings = stringCount(*config, note);
    // The partials up to the highest string's Nyquist frequency.
    const double detune = engine_core::curveAt(config->unisonDetune, note);
    const double highest =
        frequency * std::exp2(stringOffset(strings, strings - 1, detune) / 1200.0);
    const std::size_t modeCount = partialCount(config->detail, highest, b, sampleRate);
    const StringPhysics string = stringPhysics(*config, note);
    const double stringTension = tension(*config, note, frequency);
    const double position = strikePosition(*hammer, note);
    const Hammer struck = hammerFor(*hammer, note);
    const auto k = static_cast<double>(strings);

    StringCoeffs coeffs{
        .modes = {},
        .unisonModes = {},
        .strikeModes = {},
        .hammer = {},
        .strings = strings,
        .modeCount = modeCount,
        .renderedModes = ((modeCount * strings) + modeLanes - 1) / modeLanes * modeLanes,
        .releaseChangesDecay = false,
        .silenceThreshold = config->silenceThreshold,
    };

    const double damper = std::log(1000.0) / config->releaseT60;
    const auto factor = [&](double rate, double samples) {
        return static_cast<float>(std::exp(-rate * samples / sampleRate));
    };

    // The strings' give at the strike point, for the substeps: the hammer's push is shared among
    // them, so they give as one string k times as heavy.
    const double modalMass = string.mu * string.length / 2.0;
    double stringGive = 0.0;
    for (std::size_t n = 0; n < modeCount; ++n) {
        const double shape = std::sin(static_cast<double>(n + 1) * pi * position);
        stringGive += shape * shape / (k * modalMass);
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
        const Unison modes = unison(*config, note, frequency, static_cast<int>(n) + 1);
        // The bridge force per metre of each string's mode: the tension times its slope at the
        // bridge, the far end from the hammer (whose strike position is measured from the near
        // end), which is n pi / L, alternating in sign as sin(n pi x / L) ends rising or falling.
        // The unison modes' displacements are shares of the strings' average, so k times it.
        // Scaled to the key's gain below.
        const double bridgeSide = n % 2 == 0 ? 1.0 : -1.0;
        const double weight = bridgeSide * k * stringTension * number * pi / string.length;
        for (std::size_t e = 0; e < modes.count; ++e) {
            const UnisonMode& mode = modes.modes.at(e);
            const double heldRate = mode.decayRate;
            // Once released, a damped mode dies at the damper's pace, or its own if that's faster.
            const double releasedRate = damped ? std::max(heldRate, damper) : heldRate;
            const double turn = 2.0 * pi * mode.frequency / sampleRate;
            const std::size_t i = (n * strings) + e;
            coeffs.modes.at(i) = {
                .cosStep = static_cast<float>(std::cos(turn)),
                .sinStep = static_cast<float>(std::sin(turn)),
                .weight = static_cast<float>(weight),
                .heldDecay = factor(heldRate, 1.0),
                .releasedDecay = factor(releasedRate, 1.0),
                .heldChunkDecay = factor(heldRate, static_cast<double>(chunkSize)),
                .releasedChunkDecay = factor(releasedRate, static_cast<double>(chunkSize))};
            coeffs.unisonModes.at(i) = {.shareRe = mode.shareRe, .shareIm = mode.shareIm};
            if (releasedRate != heldRate) {
                coeffs.releaseChangesDecay = true;
            }
        }
        // A pinned stiff string's modes are still sines, so the hammer pushes mode n as its shape
        // at the strike point allows: a push of F dt starts it ringing as 2 shape F dt / (mu L
        // omega) sin(omega t), each of the k strings taking 1/k of the push.
        const double shape = std::sin(number * pi * position);
        const double omega = 2.0 * pi * modes.sharedFrequency;
        const double decay = std::exp(-modes.sharedDecayRate * step);
        coeffs.strikeModes.at(n) = {.shape = shape,
                                    .push = shape / (k * modalMass * omega),
                                    .cosStep = decay * std::cos(omega * step),
                                    .sinStep = decay * std::sin(omega * step)};
    }

    // Scaled so the touch's fastest hammer makes the key peak at its gain: while it touches the
    // strings, and ringing over the two periods of the fundamental after it leaves.
    StringKey key{.coeffs = coeffs, .state = {}};
    const auto window = static_cast<std::size_t>(2.0 * sampleRate / frequency);
    const double peak = modeCount > 0 ? strikePeak(key, window) : 0.0;
    const double scale = peak > 0.0 ? config->gain / peak : 0.0;
    for (std::size_t i = 0; i < modeCount * strings; ++i) {
        key.coeffs.modes.at(i).weight = static_cast<float>(key.coeffs.modes.at(i).weight * scale);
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
    return rendered;
}

/// The hammer has left: shares each partial's shared motion out among its unison modes again.
void shareOut(StringState& state, const StringCoeffs& coeffs) noexcept {
    const std::size_t strings = coeffs.strings;
    const std::size_t partials = std::min(state.sharedCount, coeffs.modeCount);
    for (std::size_t n = 0; n < partials; ++n) {
        const auto re = static_cast<double>(state.shared.at(n).cos);
        const auto im = static_cast<double>(state.shared.at(n).sin);
        for (std::size_t e = 0; e < strings; ++e) {
            ModeState& mode = state.modes.at((n * strings) + e);
            const UnisonModeCoeffs& share = coeffs.unisonModes.at((n * strings) + e);
            mode.cos = static_cast<float>(static_cast<double>(mode.cos) +
                                          ((share.shareRe * re) - (share.shareIm * im)));
            mode.sin = static_cast<float>(static_cast<double>(mode.sin) +
                                          ((share.shareRe * im) + (share.shareIm * re)));
        }
    }
    state.shared = {};
    state.sharedCount = 0;
    state.ringingUnderHammer = false;
    state.decayChanged = true;
    state.loudness = loudnessOf(std::span(state.modes).first(state.soundingModes));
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
            // The hammer works on the strings' shared motion; what's left in the modes rings on
            // alongside, and takes the shared motion back once the hammer has left.
            const auto shared = std::span(state.shared).first(state.sharedCount);
            const std::size_t struck = renderStrike(state, coeffs, shared, chunk);
            if (state.ringingUnderHammer) {
                renderFree(state, coeffs, modes, chunk.first(struck));
            }
            if (!state.hammer.flying) {
                shareOut(state, coeffs);
            }
            chunk = chunk.subspan(struck);
        }
        renderFree(state, coeffs, modes, chunk);
        if (state.sinceTrued == chunkSize) {
            trueUp(state, coeffs, modes);
        }
    }
    return key;
}

namespace {

/// `state`'s modes laid out for `strings` strings a partial instead of `was`: each partial's
/// strings carry on moving together, as their average did. The sound is their average, so it
/// carries on unbroken.
void restring(StringState& state, std::size_t was, const StringCoeffs& coeffs) noexcept {
    std::array<ModeState, maxKeyModes> moved{};
    const std::size_t strings = coeffs.strings;
    for (std::size_t n = 0; n < coeffs.modeCount && n * was < state.soundingModes; ++n) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t e = 0; e < was; ++e) {
            re += static_cast<double>(state.modes.at((n * was) + e).cos);
            im += static_cast<double>(state.modes.at((n * was) + e).sin);
        }
        const float weight = state.modes.at(n * was).weight;
        for (std::size_t e = 0; e < strings; ++e) {
            const UnisonModeCoeffs& share = coeffs.unisonModes.at((n * strings) + e);
            const auto cos = static_cast<float>((share.shareRe * re) - (share.shareIm * im));
            const auto sin = static_cast<float>((share.shareRe * im) + (share.shareIm * re));
            moved.at((n * strings) + e) = {
                .cos = cos, .sin = sin, .radius = std::hypot(cos, sin), .weight = weight};
        }
    }
    state.modes = moved;
    state.soundingModes = coeffs.renderedModes;
    state.decayChanged = true;
}

} // namespace

StringKey adopt(StringKey live, const StringKey& fresh) noexcept {
    const StringCoeffs before = live.coeffs;
    live.coeffs = fresh.coeffs;
    StringState& state = live.state;
    if (fresh.coeffs.strings != before.strings) {
        restring(state, before.strings, live.coeffs);
    } else {
        // A partial still sounding that the new settings don't have (a new tuning put it at or
        // above the Nyquist frequency) keeps turning as it did until the next strike stops it,
        // rather than freezing where it is.
        for (std::size_t i = fresh.coeffs.modeCount * fresh.coeffs.strings; i < state.soundingModes;
             ++i) {
            live.coeffs.modes.at(i) = before.modes.at(i);
            live.coeffs.modes.at(i).weight = 0.0F; // stops at the next strike
            live.coeffs.unisonModes.at(i) = before.unisonModes.at(i);
        }
    }
    // A partial the hammer is still pushing that the new settings don't have keeps its turn over a
    // substep, rescaled to the new settings' substep, so the hammer turns it at its own rate.
    for (std::size_t n = fresh.coeffs.modeCount; n < state.sharedCount; ++n) {
        StrikeModeCoeffs kept = before.strikeModes.at(n);
        const double steps = fresh.coeffs.hammer.step / before.hammer.step;
        const double angle = std::atan2(kept.sinStep, kept.cosStep) * steps;
        const double shrink = std::pow(std::hypot(kept.cosStep, kept.sinStep), steps);
        kept.cosStep = shrink * std::cos(angle);
        kept.sinStep = shrink * std::sin(angle);
        live.coeffs.strikeModes.at(n) = kept;
    }
    // If the modes' decay changed, it did so partway to the next boundary.
    for (std::size_t i = 0; i < state.soundingModes; ++i) {
        const ModeCoeffs& was = before.modes.at(i);
        const ModeCoeffs& now = live.coeffs.modes.at(i);
        if (was.heldDecay != now.heldDecay || was.releasedDecay != now.releasedDecay) {
            state.decayChanged = true;
        }
    }
    return live;
}

bool isSilent(const StringKey& key) noexcept {
    return !key.state.hammer.flying && key.state.loudness < key.coeffs.silenceThreshold;
}

} // namespace pianolab::models
