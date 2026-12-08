#include "mode_kernel.hpp"
#include "unison_draw.hpp"

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/key_bridge.hpp>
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

static_assert(modeLanes == kernel::lanes, "a key's modes are padded to whole kernel groups");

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
    double core = 0.0;         ///< the steel core's diameter, in m
    double modulus = 0.0;      ///< the core's Young's modulus, in Pa
    /// The core's stretching stiffness E S, S its cross-section, in N: the winding, wrapped round
    /// it, adds weight but takes almost none of a stretch.
    double stretching = 0.0;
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
            .bendingForce = pi * pi * bending / (length * length),
            .core = core,
            .modulus = modulus,
            .stretching = modulus * pi * core2 / 4.0};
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

/// What mode `number`, sounding at `frequency` hertz, on `string` held at `stringTension` newtons,
/// loses inside the string and to the air, each in nepers per second (see `decayRate`); its
/// `bridge` is left at 0.
Losses ownLosses(const StringPhysics& string, double stringTension, int number,
                 double frequency) noexcept {
    using std::numbers::pi;
    const double drag =
        (2.0 * pi * airViscosity) +
        (2.0 * pi * string.diameter * std::sqrt(pi * airViscosity * airDensity * frequency));
    const double air = drag / (2.0 * pi * string.mu * frequency);
    // Bending's share of the mode's stiffness: E I k^2 / (T + E I k^2), k = n pi / L, which is
    // B n^2 / (1 + B n^2) with the string's own B.
    const double n = number;
    const double bent = string.bendingForce * n * n / stringTension;
    const double share = bent / (1.0 + bent);
    const double viscoelastic = viscoelasticLossAngle * share;
    const double strength = string.modulus * steelExpansion * steelExpansion * roomTemperature /
                            (steelDensity * steelHeatCapacity);
    const double wt = 2.0 * pi * frequency * string.core * string.core / (13.55 * steelDiffusivity);
    const double thermoelastic = strength * share * wt / (1.0 + (wt * wt));
    return {.air = pi * frequency * air,
            .steel = pi * frequency * viscoelastic,
            .heat = pi * frequency * thermoelastic,
            .bridge = 0.0};
}

/// The decay rate, in nepers per second, that mode `number`, sounding at `frequency` hertz, on
/// `string` held at `stringTension` newtons, loses inside the string and to the air (see
/// `decayRate`).
double ownDecayRate(const StringPhysics& string, double stringTension, int number,
                    double frequency) noexcept {
    return ownLosses(string, stringTension, number, frequency).total();
}

/// The bridge's share at `frequency` hertz (see `decayRate` and `unison`): the tension over the
/// length, times the board's mobility there as the strings feel it, in 1/s.
std::complex<double> bridgeShare(const StringPhysics& string, double stringTension,
                                 const KeyBridge& bridge, double frequency) noexcept {
    return stringTension / string.length * feltMobility(bridge, frequency);
}

} // namespace

namespace {

using Complex = std::complex<double>;

/// The most a unison mode's share may be, in size: past it, two modes nearly cancel (see
/// `unison`).
constexpr double maxShare = 8.0;

/// How the bridge couples a partial's strings (see `unison`): the bridge's share b at the
/// partial's frequency, and, near one of the board's modes, that mode as a pole of b,
/// strength / (s - pole), the rest of b, rest, taken as it is at the partial's frequency.
struct Coupling {
    Complex bridge;
    bool resonant = false;
    Complex pole;
    Complex strength;
    Complex rest;
};

/// The coupling of partial `number` of a string with `string`'s physics, at `stringTension`, at
/// `frequency` hertz, on `bridge`.
Coupling couplingAt(const StringPhysics& string, double stringTension, const KeyBridge& bridge,
                    double frequency) noexcept {
    using std::numbers::pi;
    Coupling coupling;
    coupling.bridge = bridgeShare(string, stringTension, bridge, frequency);
    if (const auto mode = resonance(bridge, frequency)) {
        coupling.resonant = true;
        coupling.pole = mode->pole;
        coupling.strength = stringTension / string.length * mode->residue;
        coupling.rest = coupling.bridge -
                        (coupling.strength / (Complex{0.0, 2.0 * pi * frequency} - mode->pole));
    }
    return coupling;
}

/// The most roots a partial's system has: one a string, and the board's mode.
constexpr std::size_t maxRoots = maxStrings + 1;

/// A unison's modes in the units the solver uses: each string's free partial d_i, less their
/// average c, over the bridge's share b, so the eigenvalues lambda = c + b mu solve
/// 1 + beta(mu) sum m_g / (mu - x_g) = 0 over the distinct x_g, m_g strings tuned to each, with
/// beta = b(lambda) / b: 1 alone, rest + strength / (mu - pole) near a mode of the board.
struct Scaled {
    std::array<Complex, maxStrings> x{};
    std::array<double, maxStrings> m{};
    /// The hammer's weights of the strings tuned to each (see `unison`), summed.
    std::array<double, maxStrings> w{};
    std::size_t groups = 0;
    bool resonant = false;
    Complex rest{1.0, 0.0};
    Complex pole{};
    Complex strength{};
};

/// beta (see `Scaled`) at `mu`, and its derivative.
Complex betaAt(const Scaled& s, Complex mu) noexcept {
    return s.resonant ? s.rest + (s.strength / (mu - s.pole)) : Complex{1.0, 0.0};
}

Complex betaSlope(const Scaled& s, Complex mu) noexcept {
    if (!s.resonant) {
        return {};
    }
    const Complex apart = mu - s.pole;
    return -s.strength / (apart * apart);
}

/// The roots mu of 1 + beta(mu) sum m_g / (mu - x_g) = 0, as the roots of the monic polynomial
/// q prod (mu - x_g) + (rest q + strength) sum m_g prod_{h != g} (mu - x_h), q = mu - pole near a
/// mode of the board (1 and 0 otherwise), by Durand and Kerner's iteration (all roots at once;
/// it settles even where two coincide, if more slowly). Returns how many there are.
std::size_t secularRoots(const Scaled& s, std::array<Complex, maxRoots>& mu) noexcept {
    const std::size_t count = s.groups + (s.resonant ? 1 : 0);
    const auto p = [&](Complex at) {
        Complex all{1.0, 0.0};
        Complex sum{0.0, 0.0};
        for (std::size_t g = 0; g < s.groups; ++g) {
            Complex others{1.0, 0.0};
            for (std::size_t h = 0; h < s.groups; ++h) {
                if (h != g) {
                    others *= at - s.x.at(h);
                }
            }
            all *= at - s.x.at(g);
            sum += s.m.at(g) * others;
        }
        if (!s.resonant) {
            return all + sum;
        }
        const Complex q = at - s.pole;
        return (q * all) + (((s.rest * q) + s.strength) * sum);
    };
    double reach = 1.0;
    for (std::size_t g = 0; g < s.groups; ++g) {
        reach += std::abs(s.x.at(g)) + (std::abs(s.rest) * s.m.at(g));
    }
    if (s.resonant) {
        reach += std::abs(s.pole) + std::sqrt(std::abs(s.strength) * static_cast<double>(s.groups));
    }
    const Complex seed{0.4, 0.9};
    Complex start = reach * seed;
    for (std::size_t r = 0; r < count; ++r) {
        mu.at(r) = start;
        start *= seed;
    }
    constexpr int maxRounds = 2000;
    for (int round = 0; round < maxRounds; ++round) {
        double moved = 0.0;
        for (std::size_t i = 0; i < count; ++i) {
            Complex apart{1.0, 0.0};
            for (std::size_t j = 0; j < count; ++j) {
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
    return count;
}

/// A mode of the system, its share of a push on the strings' average, and of a push split among
/// them by the hammer's weights (see `unison`).
struct Root {
    Complex lambda;
    Complex share;
    Complex struck;
};

/// The modes of strings whose free partials are `free` (each -decay + i omega), coupled by
/// `coupling` (see `unison`) and struck as `weights` has it, the `free.size()` (distinct) ones a
/// push on the strings moves most; sets `amplification` to the larger sum of their shares' sizes,
/// even or struck: 1 at best, large where two modes nearly cancel. Returns how many there are.
std::size_t coupledModes(std::span<const Complex> free, const Coupling& coupling,
                         std::array<Root, maxRoots>& modes, double& amplification,
                         const std::array<double, maxStrings>& weights = evenStrike) noexcept {
    const auto strings = static_cast<double>(free.size());
    Complex centre{};
    for (const Complex d : free) {
        centre += d;
    }
    centre /= strings;
    const Complex b = coupling.bridge;
    Scaled s;
    for (std::size_t i = 0; i < free.size(); ++i) {
        const Complex x = (free[i] - centre) / b;
        std::size_t g = 0;
        while (g < s.groups && s.x.at(g) != x) {
            ++g;
        }
        if (g == s.groups) {
            s.x.at(g) = x;
            ++s.groups;
        }
        s.m.at(g) += 1.0;
        s.w.at(g) += weights.at(i);
    }
    if (coupling.resonant) {
        s.resonant = true;
        s.rest = coupling.rest / b;
        s.pole = (coupling.pole - centre) / b;
        s.strength = coupling.strength / (b * b);
    }
    std::array<Complex, maxRoots> mu{};
    const std::size_t count = secularRoots(s, mu);
    amplification = 0.0;
    for (std::size_t r = 0; r < count; ++r) {
        Complex squares{};
        for (std::size_t g = 0; g < s.groups; ++g) {
            const Complex apart = mu.at(r) - s.x.at(g);
            squares += s.m.at(g) / (apart * apart);
        }
        // A push on the strings' average, observed there, is S / (k (1 + b S)) with
        // S = sum 1 / (s - d_i) (Sherman and Morrison): each mode's share is its residue,
        // 1 / (k (b' + b^2 sum 1 / (lambda - d_i)^2)), which in these units is:
        const Complex beta = betaAt(s, mu.at(r));
        const Complex share = 1.0 / (strings * (betaSlope(s, mu.at(r)) + (beta * beta * squares)));
        // Pushed as the hammer's weights split it instead, the residue's numerator is
        // sum w_i / (lambda - d_i) in place of sum 1 / (lambda - d_i), which is -1 / b there:
        // the share times -beta sum w_g / (mu - x_g), in these units.
        Complex weighted{};
        for (std::size_t g = 0; g < s.groups; ++g) {
            weighted += s.w.at(g) / (mu.at(r) - s.x.at(g));
        }
        const Complex struck = -share * beta * weighted;
        if (!std::isfinite(share.real()) || !std::isfinite(share.imag()) ||
            !std::isfinite(struck.real()) || !std::isfinite(struck.imag())) {
            amplification = std::numeric_limits<double>::infinity();
            return 0;
        }
        modes.at(r) = {.lambda = centre + (b * mu.at(r)), .share = share, .struck = struck};
    }
    // Near a mode of the board, the system has one more mode than there are strings: the one
    // nearest the board's own is mostly the board's, which isn't rendered on its own. It's folded
    // into the strings' mode nearest it, their shares added and its frequency and decay their
    // average weighted by what each carries over its life, its share squared over its decay: a
    // push still moves the strings as far as it pushes them (their shares sum to 1), and where a
    // string and the mode ring as one, as two modes a hair apart that beat, the partial sounds
    // where the pair does, between them. Far from the mode, the board's share is a few
    // ten-thousandths and dies thousands of times faster, and folding it in changes nothing heard.
    const std::size_t kept = s.groups;
    if (count > kept) {
        std::size_t boardRoot = 0;
        for (std::size_t r = 1; r < count; ++r) {
            if (std::abs(mu.at(r) - s.pole) < std::abs(mu.at(boardRoot) - s.pole)) {
                boardRoot = r;
            }
        }
        std::swap(modes.at(boardRoot), modes.at(kept));
        const Root& board = modes.at(kept);
        std::size_t nearest = 0;
        for (std::size_t r = 1; r < kept; ++r) {
            if (std::abs(modes.at(r).lambda - board.lambda) <
                std::abs(modes.at(nearest).lambda - board.lambda)) {
                nearest = r;
            }
        }
        Root& into = modes.at(nearest);
        const auto carried = [](const Root& root) {
            return std::norm(root.share) / std::max(-root.lambda.real(), 1e-12);
        };
        const double weight = carried(into);
        const double boardWeight = carried(board);
        into.lambda =
            ((weight * into.lambda) + (boardWeight * board.lambda)) / (weight + boardWeight);
        into.share += board.share;
        into.struck += board.struck;
    }
    double struckAmplification = 0.0;
    for (std::size_t r = 0; r < kept; ++r) {
        amplification += std::abs(modes.at(r).share);
        struckAmplification += std::abs(modes.at(r).struck);
    }
    amplification = std::max(amplification, struckAmplification);
    if (!std::isfinite(amplification)) {
        amplification = std::numeric_limits<double>::infinity();
        return 0;
    }
    return kept;
}

/// The mode a push on strings tuned alike, `free`'s average, moves most: the strings moving
/// together (see `Unison::sharedFrequency`).
Root together(std::span<const Complex> free, const Coupling& coupling) noexcept {
    Complex centre{};
    for (const Complex d : free) {
        centre += d;
    }
    centre /= static_cast<double>(free.size());
    std::array<Complex, maxStrings> alike{};
    std::ranges::fill(alike, centre);
    std::array<Root, maxRoots> modes{};
    double amplification = 0.0;
    if (coupledModes(std::span(alike).first(free.size()), coupling, modes, amplification) == 0) {
        // Never expected: the bridge's share once for each string.
        return {.lambda = centre - (static_cast<double>(free.size()) * coupling.bridge),
                .share = 1.0,
                .struck = 1.0};
    }
    return modes[0];
}

} // namespace

Losses lossesOf(const StringConfig& config, int note, double pitch, int number,
                const KeyBridge& bridge) noexcept {
    const double b = inharmonicity(config, note, pitch);
    const StringPhysics string = stringPhysics(config, note);
    const double stringTension = tension(config, note, pitch);
    const double frequency = pitch * partialRatio(number, b);
    Losses losses = ownLosses(string, stringTension, number, frequency);
    const double own = losses.total();
    const Coupling coupling = couplingAt(string, stringTension, bridge, frequency);
    if (coupling.bridge != Complex{}) {
        const std::array free{Complex{-own, 2.0 * std::numbers::pi * frequency}};
        losses.bridge = -together(free, coupling).lambda.real() - own;
    }
    return losses;
}

double decayRate(const StringConfig& config, int note, double pitch, int number,
                 const KeyBridge& bridge) noexcept {
    return lossesOf(config, note, pitch, number, bridge).total();
}

std::size_t stringCount(const StringConfig& config, int note) noexcept {
    const double strings = std::round(engine_core::curveAt(config.strings, note));
    return std::clamp(static_cast<std::size_t>(strings), std::size_t{1}, maxStrings);
}

std::array<double, maxStrings> unisonOffsets(const StringConfig& config, int note) noexcept {
    std::array<double, maxStrings> offsets{};
    const std::size_t strings = stringCount(config, note);
    if (strings < 2) {
        return offsets;
    }
    const double reach = 1.5 * engine_core::curveAt(config.unisonDetune, note);
    for (std::size_t i = 0; i < strings; ++i) {
        offsets.at(i) = reach * detail::unisonDraw(note, i, detail::UnisonDraw::Tuning);
    }
    return offsets;
}

Unison unison(const StringConfig& config, int note, double pitch, int number,
              const KeyBridge& keyBridge, const std::array<double, maxStrings>& weights) noexcept {
    using std::numbers::pi;
    const StringPhysics string = stringPhysics(config, note);
    const double stringTension = tension(config, note, pitch);
    const double b = inharmonicity(config, note, pitch);
    const Coupling coupling =
        couplingAt(string, stringTension, keyBridge, pitch * partialRatio(number, b));
    const std::size_t strings = stringCount(config, note);
    const std::array<double, maxStrings> offsets = unisonOffsets(config, note);
    // Each string's offset times `scale`: 1 as tuned.
    const auto freeAt = [&](double scale) {
        std::array<Complex, maxStrings> free{};
        for (std::size_t i = 0; i < strings; ++i) {
            const double frequency =
                pitch * std::exp2(offsets.at(i) * scale / 1200.0) * partialRatio(number, b);
            const double own = ownDecayRate(string, stringTension, number, frequency);
            free.at(i) = {-own, 2.0 * pi * frequency};
        }
        return free;
    };
    Unison found;
    if (coupling.resonant) {
        // Two resonances coupled by g split once g passes half the gap between their decays.
        const double alone =
            ownDecayRate(string, stringTension, number, pitch * partialRatio(number, b));
        const double g = std::sqrt(static_cast<double>(strings) * std::abs(coupling.strength));
        found.ringsWithBoard = 2.0 * g > std::abs(-coupling.pole.real() - alone);
    }
    const auto solve = [&](double scale, double& amplification) {
        const auto free = freeAt(scale);
        const auto span = std::span(free).first(strings);
        if (coupling.bridge == Complex{}) {
            // A bridge that doesn't give: each string alone, each the hammer's weight of a push.
            amplification = 1.0;
            found.count = strings;
            const auto k = static_cast<double>(strings);
            for (std::size_t i = 0; i < strings; ++i) {
                found.modes.at(i) = {.frequency = span[i].imag() / (2.0 * pi),
                                     .decayRate = -span[i].real(),
                                     .shareRe = 1.0 / k,
                                     .shareIm = 0.0,
                                     .struckRe = weights.at(i) / k,
                                     .struckIm = 0.0};
            }
            return;
        }
        std::array<Root, maxRoots> modes{};
        found.count = coupledModes(span, coupling, modes, amplification, weights);
        for (std::size_t e = 0; e < found.count; ++e) {
            found.modes.at(e) = {.frequency = modes.at(e).lambda.imag() / (2.0 * pi),
                                 .decayRate = -modes.at(e).lambda.real(),
                                 .shareRe = modes.at(e).share.real(),
                                 .shareIm = modes.at(e).share.imag(),
                                 .struckRe = modes.at(e).struck.real(),
                                 .struckIm = modes.at(e).struck.imag()};
        }
    };
    // Moving together, the strings tuned as the key is: on a bridge that doesn't give, at their
    // average.
    {
        const auto free = freeAt(1.0);
        const auto span = std::span(free).first(strings);
        Complex average{};
        for (const Complex d : span) {
            average += d / static_cast<double>(strings);
        }
        const Root shared = coupling.bridge == Complex{}
                                ? Root{.lambda = average, .share = 1.0, .struck = 1.0}
                                : together(span, coupling);
        found.sharedFrequency = shared.lambda.imag() / (2.0 * pi);
        found.sharedDecayRate = -shared.lambda.real();
    }
    double amplification = 0.0;
    solve(1.0, amplification);
    // Near an exceptional point, the least move of the detune that keeps the shares in hand.
    constexpr int maxTries = 400;
    for (int t = 1; t <= maxTries && amplification > maxShare; ++t) {
        // Up 0.5%, down 0.5%, up 1%, down 1%, ...
        const int steps = (t + 1) / 2;
        const double move = 0.005 * static_cast<double>(steps) * (t % 2 == 1 ? 1.0 : -1.0);
        solve(1.0 + move, amplification);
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

double tunedOnBoard(const StringConfig& config, int note, double pitch,
                    const KeyBridge& bridge) noexcept {
    // Away from the board's modes the bridge's share hardly changes over the few cents it moves
    // the strings, and a step or two settle it. On one, the sound moves less (or more) than the
    // strings as they're tuned, so each step is a secant's: by how far the last one moved it.
    const auto off = [&](double tuned) {
        return unison(config, note, tuned, 1, bridge).sharedFrequency - pitch;
    };
    double before = pitch;
    double offBefore = off(before);
    double tuned = pitch - offBefore;
    constexpr int mostSteps = 32;
    constexpr double settled = 1e-10;
    for (int step = 0; step < mostSteps; ++step) {
        const double now = off(tuned);
        if (std::abs(now) <= settled * pitch) {
            break;
        }
        const double slope = (now - offBefore) / (tuned - before);
        before = tuned;
        offBefore = now;
        // A slope far from the strings' own (1) only near a mode; never flat or backwards.
        tuned -= now / (std::isfinite(slope) && slope > 0.05 ? slope : 1.0);
    }
    return tuned;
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

/// How many longitudinal modes are rendered side by side: a key has few, so a narrow group wastes
/// less on padding than a whole vector would.
constexpr std::size_t longLanes = 4;

/// Each partial's displacement (the strings' average) at each sample of a chunk, from which the
/// stretch drives the longitudinal modes.
using Motion = std::array<std::array<float, chunkSize>, maxModes>;

/// The most substeps a sample the strike takes, however stiff the felt.
constexpr std::size_t maxSubsteps = 256;

/// The fewest substeps a sample the strike takes: one leaves the strings' fastest partials, which
/// turn most of the way round in a sample, pushed by a force held a whole sample, and A0 struck
/// hard by the fitted hammers (7.5), its flatter felt firm from the first touch, came out 3.5%
/// slower than eight times as many substeps would have it.
constexpr std::size_t minSubsteps = 2;

/// How far the stiffest contact may turn in one substep, in radians: well inside the 2 at which
/// the felt's force, updated a step at a time, would start feeding the strike energy, and close
/// enough that eight times the substeps change the strike by under 3% (the hammer tests): 0.4
/// stopped short of that for C8 struck hard by the fitted hammers (7.5).
constexpr double maxContactTurn = 0.2;

/// The longest the hammer is followed after a strike, in seconds.
constexpr double maxFlight = 0.05;

/// Below this share of the silence threshold a mode is silent beyond hearing: it stops here,
/// before it decays on into denormals, which are slow on many CPUs.
constexpr double silentModeShare = 1e-3;

/// The same for a string the board is moving (6.6), which may be building up from far below it:
/// what one chunk of the board's motion gives a mode at the edge of being heard can be a few
/// thousandths of the threshold.
constexpr double stirredModeShare = 1e-6;

/// How many substeps a sample the strike needs to stay stable, at `sampleRate`. The stiffest
/// contact is at the fastest hammer's deepest squash, which is deepest against a string that
/// doesn't give: x = ((p + 1) m v^2 / (2 K))^(1 / (p + 1)), where the felt's stiffness is
/// p K x^(p - 1). It works between the hammer's mass and the string's at the strike point, which
/// gets all the modes' pushes at once: 1 / m + sum of 2 shape^2 / (mu L). The felt's loss damps
/// it as a dashpot, which `renderStrike` works out against its own push, so it needs no more.
std::size_t strikeSubsteps(const Hammer& hammer, double speed, double stringGive,
                           double sampleRate) noexcept {
    const double p = hammer.exponent;
    const double squash = std::pow(
        (p + 1.0) * hammer.mass * speed * speed / (2.0 * hammer.stiffness), 1.0 / (p + 1.0));
    const double felt = p * hammer.stiffness * std::pow(squash, p - 1.0);
    const double give = (1.0 / hammer.mass) + stringGive;
    const double turn = std::sqrt(felt * give) / sampleRate;
    const double substeps = std::ceil(turn / maxContactTurn);
    return std::clamp(static_cast<std::size_t>(substeps), minSubsteps, maxSubsteps);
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
        const ModeCoeffs& from = coeffs.modes.at(i);
        mode.weight = from.weight;
        if (i >= state.soundingModes || mode.weight == 0.0F) {
            // Not sounding until now, or no longer in the settings: it starts from rest.
            mode = {.cos = 0.0F, .sin = 0.0F, .radius = 0.0F, .weight = mode.weight};
        }
        mode.left = from.weight * from.left;
        mode.right = from.weight * from.right;
    }
    state.soundingModes = coeffs.renderedModes;
    // The longitudinal modes too: a mode the new set doesn't have stops.
    state.longitudinal = coeffs.longitudinal;
    for (std::size_t k = coeffs.longitudinal.count; k < maxLongModes; ++k) {
        state.longModes.at(k) = {};
    }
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
        state.metRe.at(n) = static_cast<float>(re);
        state.metIm.at(n) = static_cast<float>(im);
        state.shared.at(n) = {.cos = static_cast<float>(re),
                              .sin = static_cast<float>(im),
                              .radius = 0.0F,
                              .weight = coeffs.modes.at(n * strings).weight,
                              .left = state.modes.at(n * strings).left,
                              .right = state.modes.at(n * strings).right};
        where += coeffs.strikeModes.at(n).shape * im;
    }
    state.sharedCount = coeffs.modeCount;
    state.ringingUnderHammer = ringing;
    state.decayChanged = true;
    // The hammer starts just touching the strings, wherever they are.
    state.hammer = {.position = where,
                    .speed = speed,
                    .force = 0.0,
                    .squashed = 0.0,
                    .samples = 0,
                    .flying = coeffs.modeCount > 0};
    state.released = false;
    return key;
}

/// Longitudinal mode `k`, at `f` hertz, moved clear of the frequencies that drive it, if it
/// sits close to one: the sums f_n + f_(n+k) of the pairs of partials from n = `firstPair` to
/// `lastPair`, `partial` giving each's frequency.
///
/// A longitudinal mode driven right at its resonance would ring tens of decibels louder than one
/// between its drive's peaks. On a real string it can't: the longitudinal motion pulls back on
/// the partials driving it and takes their energy, which keeps it in hand (Bank, PhD thesis 2006,
/// section 5.4.2). That feedback isn't modelled, and is significant only there, so the mode is
/// moved off such a peak instead, as Bank does (section 6.3.4): it's kept at least a quarter of
/// the way from each of the two peaks either side of it to the other, the least move that keeps
/// it out of the middle of none. That's at most a few percent of its frequency, well within what
/// the string's design pins it to.
template <typename Partial>
double clearOfDrive(double f, std::size_t k, std::size_t firstPair, std::size_t lastPair,
                    const Partial& partial) noexcept {
    std::array<double, maxModes> peaks{};
    std::size_t count = 0;
    for (std::size_t n = firstPair; n <= lastPair; ++n) {
        peaks.at(count++) = partial(n + k) + partial(n);
    }
    if (count < 2) {
        return f;
    }
    const auto found = std::span(peaks).first(count);
    std::ranges::sort(found);
    // The peaks either side of it, or the two nearest where it's beyond them all.
    const auto above = std::ranges::upper_bound(found, f);
    const auto upper = std::clamp(above, found.begin() + 1, found.end() - 1);
    const double low = *(upper - 1);
    const double high = *upper;
    const double clearance = (high - low) / 4.0;
    if (f < low + clearance && f > low - clearance) {
        return f < low ? low - clearance : low + clearance;
    }
    if (f > high - clearance && f < high + clearance) {
        return f > high ? high + clearance : high - clearance;
    }
    return f;
}

/// Sets up `coeffs`' stretch: the glide's and the gate's scales, and the longitudinal modes, for
/// `string` held at `stringTension` newtons, sounding at `frequency` hertz with inharmonicity `b`.
/// `heard` turns one newton of one string's pull on the bridge into the sound's units, for all the
/// key's strings.
///
/// The longitudinal modes (Bank, PhD thesis 2006, section 5.3): along its length the string is a
/// bar held at both ends, its mode k at k / (2 L) sqrt(E S / mu), E S its core's stretching
/// stiffness and mu its whole weight per metre, winding included. They're driven by the stretch,
/// worked out from the transverse modes y_n: mode k by the force -E S pi^3 / (8 L^2) k P_k, with
/// P_k = sum over n of (k - n) n y_(k-n) y_n (the pairs whose numbers add up to k) + 2 (k + n) n
/// y_(k+n) y_n (those k apart) (eq. 5.36). Each responds as 2 / (L mu) e^(-a t) sin(w t) / w
/// (eq. 5.30). The steel's own losses damp them, all of it stretched, not bent, so its full loss
/// angle: they die in about a tenth of a second, as Bank measured one on an F1 string (0.15 s).
/// What the bridge hears is the pull E S (k pi / L) (-1)^k times each mode's displacement, less
/// its part that only follows the drive (the uniform tension, whose steady part isn't sound and
/// whose double-frequency part Bank finds well below the rest): the ringing and the partials it
/// lifts near its resonance (eq. 6.1, and the high-pass of section 6.3.3).
///
/// They're the modes below the Nyquist frequency that the transverse partials' sums reach, at
/// most `maxLongModes`, and still below it once kept clear of the sums.
///
/// Each mode's drive takes only the pairs it lifts: those whose sum frequency it answers at least
/// four times (12 dB) as strongly as the uniform tension would, from sqrt(4/5) to sqrt(4/3) times
/// its frequency, and below the Nyquist frequency, so the product can't alias. Each pair's product
/// also has their difference frequency, far below the mode, where it barely answers. The pairs
/// whose numbers add up to k sum to about k times the pitch, far below even the first mode (more
/// than 10 times the pitch, as Conklin found), so none of them is among them. What's left out is
/// within 12 dB of the uniform tension's own sound, which Bank finds well below the rest; leaving
/// out the pairs from 6 to 12 dB above it changes the phantoms by under a decibel. And it saves
/// most of the drive's work: a mode needs a few pairs, not every partial.
void stretchString(StringCoeffs& coeffs, const StringPhysics& string, double stringTension,
                   double frequency, double b, double heard, double sampleRate) noexcept {
    using std::numbers::pi;
    const double length = string.length;
    const double stiffness = string.stretching;
    coeffs.stretchPerSquare = stiffness * pi * pi / (8.0 * length * length * stringTension);
    coeffs.longitudinal = {.modes = {}, .count = 0, .partials = 0};
    if (coeffs.modeCount == 0) {
        return;
    }
    const double nyquist = sampleRate / 2.0;
    const auto partial = [&](std::size_t number) {
        return frequency * partialRatio(static_cast<int>(number), b);
    };
    const double reach = 2.0 * partial(coeffs.modeCount);
    const double first = std::sqrt(stiffness / string.mu) / (2.0 * length);
    const double drive = stiffness * pi * pi * pi / (8.0 * length * length);
    const double response = 2.0 / (length * string.mu);
    // A stretch strains the whole cross-section alike, so no heat flows across it.
    const double loss = pi * viscoelasticLossAngle;
    std::size_t partials = 0;
    for (std::size_t k = 1; k <= maxLongModes; ++k) {
        const auto number = static_cast<double>(k);
        if (number * first >= nyquist || number * first > reach) {
            break;
        }
        const double from = number * first * std::sqrt(4.0 / 5.0);
        const double to = std::min(number * first * std::sqrt(4.0 / 3.0), nyquist);
        const auto sum = [&](std::size_t n) { return partial(n) + partial(n + k); };
        std::size_t firstPair = 1;
        while (firstPair + k <= coeffs.modeCount && sum(firstPair) < from) {
            ++firstPair;
        }
        std::size_t lastPair = firstPair - 1;
        while (lastPair + 1 + k <= coeffs.modeCount && sum(lastPair + 1) < to) {
            ++lastPair;
        }
        const double f = clearOfDrive(number * first, k, firstPair, lastPair, partial);
        if (f >= nyquist) {
            // Moved off a sum just under the Nyquist frequency, it would alias.
            break;
        }
        if (lastPair >= firstPair) {
            partials = std::max(partials, lastPair + k);
        }
        const double rate = loss * f;
        const double omega = 2.0 * pi * f;
        const double damped = std::sqrt((omega * omega) - (rate * rate));
        const Complex pole = std::exp(Complex{-rate, damped} / sampleRate);
        const double rest = (1.0 / (1.0 - pole)).imag();
        const double side = k % 2 == 0 ? 1.0 : -1.0;
        // The drive's -E S pi^3 / (8 L^2) k, the resonator's 2 / (L mu) / (w fs), and the pull's
        // -E S k pi / L (-1)^k.
        const double weight = longitudinalCoupling * heard * (stiffness * number * pi / length) *
                              side * drive * number * response / (damped * sampleRate);
        coeffs.longitudinal.modes.at(k - 1) = {.poleRe = static_cast<float>(pole.real()),
                                               .poleIm = static_cast<float>(pole.imag()),
                                               .rest = static_cast<float>(rest),
                                               .weight = static_cast<float>(weight),
                                               .firstPair = firstPair,
                                               .lastPair = lastPair};
        coeffs.longitudinal.count = k;
    }
    coeffs.longitudinal.partials = partials;
}

} // namespace

namespace {

/// Sets partial `n`'s part of `sympathy` (see `SympathyCoeffs`): its strings' shared motion,
/// moving as `struck` says, `weight` newtons on the bridge per metre of it, its strings' modal
/// mass together `mass`, at `sampleRate`.
///
/// The bridge's motion u pushes each string's mode by c u, c = `weight` over the strings, and
/// the shared motion's velocity by c u / (modal mass), so its state (velocity over omega) by
/// c u / (m omega) a second: `push`, for a sample.
void sympathize(SympathyCoeffs& sympathy, std::size_t n, double weight, double mass,
                const Unison& struck, double sampleRate) noexcept {
    using std::numbers::pi;
    const double omega = 2.0 * pi * struck.sharedFrequency;
    if (!(omega > 0.0) || n >= maxModes) {
        return;
    }
    const double decay = struck.sharedDecayRate / sampleRate;
    sympathy.turn.at(n) = static_cast<float>(omega / sampleRate);
    sympathy.decay.at(n) = static_cast<float>(decay);
    const Complex chunk =
        std::exp(Complex{-decay, omega / sampleRate} * static_cast<double>(chunkSize));
    sympathy.chunkRe.at(n) = static_cast<float>(chunk.real());
    sympathy.chunkIm.at(n) = static_cast<float>(chunk.imag());
    sympathy.partials = std::max(sympathy.partials, n + 1);
    if (struck.ringsWithBoard) {
        // It and the board ring as one, which no fixed gain describes (see
        // `Unison::ringsWithBoard`).
        return;
    }
    sympathy.push.at(n) = static_cast<float>(weight / mass / omega / sampleRate);
    sympathy.hold.at(n) = static_cast<float>(std::abs(weight) / std::max(decay, 1e-12));
}

} // namespace

StringKey makeStringKey(int note, double frequency, const engine_core::Valid<StringConfig>& config,
                        const engine_core::Valid<HammerConfig>& hammer,
                        const engine_core::Valid<TouchConfig>& touch, double sampleRate,
                        const KeyBridge& bridge, const KeyHearing& hearing) noexcept {
    using std::numbers::pi;
    const bool damped = std::cmp_less_equal(note, config->highestDamper);
    const double b = inharmonicity(*config, note, frequency);
    const std::size_t strings = stringCount(*config, note);
    // The partials up to the highest string's Nyquist frequency.
    const std::array<double, maxStrings> offsets = unisonOffsets(*config, note);
    const double highest =
        frequency *
        std::exp2(*std::max_element(offsets.begin(),
                                    offsets.begin() + static_cast<std::ptrdiff_t>(strings)) /
                  1200.0);
    const std::array<double, maxStrings> weights = strikeWeights(*hammer, strings, note);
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
        .silenceThreshold = config->silenceThreshold / hearing.perNewton,
        .stretchPerSquare = 0.0,
        .longitudinal = {},
        .sympathy = {},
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
                     .loss = struck.loss,
                     .give = (1.0 / struck.mass) + stringGive,
                     .substeps = substeps,
                     .step = step,
                     .maxSamples = static_cast<std::size_t>(maxFlight * sampleRate),
                     .touch = *touch};

    for (std::size_t n = 0; n < modeCount; ++n) {
        const double number = static_cast<double>(n) + 1.0;
        const Unison modes =
            unison(*config, note, frequency, static_cast<int>(n) + 1, bridge, weights);
        // The bridge force per metre of each string's mode: the tension times its slope at the
        // bridge, the far end from the hammer (whose strike position is measured from the near
        // end), which is n pi / L, alternating in sign as sin(n pi x / L) ends rising or falling.
        // The unison modes' displacements are shares of the strings' average, so k times it.
        const double bridgeSide = n % 2 == 0 ? 1.0 : -1.0;
        const double weight = bridgeSide * k * stringTension * number * pi / string.length;
        // It pushes on the board's modes, which carry what reaches them, its strike's shove
        // included; above them, where the board is statistical, it's heard directly instead once
        // the hammer has left (see `ModeState`).
        const bool direct = modes.sharedFrequency >= hearing.from;
        const std::array<double, 2> heard =
            direct ? heardDirectly(hearing, bridge, modes.sharedFrequency)
                   : std::array<double, 2>{};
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
                .releasedChunkDecay = factor(releasedRate, static_cast<double>(chunkSize)),
                .glide = static_cast<float>(turn / (2.0 * (1.0 + (b * number * number)))),
                .maxGlide = turn > pi / 2.0 ? static_cast<float>(std::tan(pi - turn))
                                            : std::numeric_limits<float>::max(),
                .left = static_cast<float>(heard[0]),
                .right = static_cast<float>(heard[1])};
            coeffs.unisonModes.at(i) = {.shareRe = mode.shareRe,
                                        .shareIm = mode.shareIm,
                                        .struckRe = mode.struckRe,
                                        .struckIm = mode.struckIm};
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
        if (modes.sharedFrequency < sympathyTop) {
            sympathize(coeffs.sympathy, n, weight, k * modalMass, modes, sampleRate);
        }
    }
    coeffs.sympathy.damper = damped;

    StringKey key{.coeffs = coeffs, .state = {}};
    stretchString(key.coeffs, string, stringTension, frequency, b, k, sampleRate);
    // The longitudinal modes too: above the board's modes, each is heard directly as well.
    Longitudinal& longitudinal = key.coeffs.longitudinal;
    for (std::size_t i = 0; i < longitudinal.count; ++i) {
        LongModeCoeffs& mode = longitudinal.modes.at(i);
        const double at =
            std::atan2(static_cast<double>(mode.poleIm), static_cast<double>(mode.poleRe)) *
            sampleRate / (2.0 * pi);
        if (at >= hearing.from) {
            const std::array<double, 2> heard = heardDirectly(hearing, bridge, at);
            mode.left = static_cast<float>(heard[0]);
            mode.right = static_cast<float>(heard[1]);
        }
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

/// Works out how far the string's swing stretches it (see `StringState::stretch`).
///
/// Swinging, the string is longer than at rest, by (1/2) the integral of its slope squared along
/// it, and its tension rises by E S over L times that. With partial n's displacement y_n, that's
/// E S pi^2 / (4 L^2) times the sum of n^2 y_n^2 (Bank, PhD thesis 2006, eq. 5.21), which over a
/// period averages to E S pi^2 / (8 L^2) times the sum of n^2 times partial n's size squared (eq.
/// 5.24). The tension stays uniform along the string for this slow part, which raises every mode's
/// pitch together: a loud note starts sharp and settles as it fades. Each partial's size is its
/// strings' average's, the sum of its modes (and of its shared motion while the hammer touches).
void stretchOf(StringState& state, const StringCoeffs& coeffs) noexcept {
    const std::size_t strings = coeffs.strings;
    const std::size_t partials = std::min(maxModes, (state.soundingModes + strings - 1) / strings);
    double squares = 0.0;
    for (std::size_t n = 0; n < std::max(partials, state.sharedCount); ++n) {
        double re = 0.0;
        double im = 0.0;
        if (n < partials) {
            for (std::size_t e = 0; e < strings; ++e) {
                re += static_cast<double>(state.modes.at((n * strings) + e).cos);
                im += static_cast<double>(state.modes.at((n * strings) + e).sin);
            }
        }
        if (n < state.sharedCount) {
            re += static_cast<double>(state.shared.at(n).cos);
            im += static_cast<double>(state.shared.at(n).sin);
        }
        const auto number = static_cast<double>(n + 1);
        squares += number * number * ((re * re) + (im * im));
    }
    state.stretch = static_cast<float>(coeffs.stretchPerSquare * squares);
}

/// At a `chunkSize` boundary: puts each mode's point back on its circle, since turning by
/// multiplication drifts off it by rounding, slowly. The circle's radius is where the mode's
/// decay has taken it over the last `chunkSize` samples, or wherever it is when the hammer, a
/// release or new settings changed it between boundaries.
void trueUp(StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes) noexcept {
    const double silent =
        coeffs.silenceThreshold * (state.stirred ? stirredModeShare : silentModeShare);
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
    stretchOf(state, coeffs);
    // The stretch drives the longitudinal modes while what they give the sound is heard against
    // the string (the hammer's strike always does; see `renderAdd`).
    const Longitudinal& longitudinal = state.longitudinal;
    state.stretching = static_cast<double>(state.longPeak) >= audibleStretch * loudness;
    state.longPeak = 0.0F;
    bool ringing = false;
    for (std::size_t k = 0; k < longitudinal.count; ++k) {
        LongModeState& mode = state.longModes.at(k);
        const double heard = std::abs(static_cast<double>(longitudinal.modes.at(k).weight)) *
                             std::hypot(mode.re, mode.im);
        if (heard < silent) {
            mode = {};
        } else {
            ringing = true;
            loudness += heard;
        }
    }
    // Below the threshold the string has died away, held or not: it stops here, so it falls
    // silent and isn't rendered again until it's struck.
    if (loudness < coeffs.silenceThreshold && !state.hammer.flying && !state.stirred) {
        for (ModeState& mode : modes) {
            mode.radius = 0.0F;
            mode.cos = 0.0F;
            mode.sin = 0.0F;
        }
        state.longModes = {};
        ringing = false;
        state.stretch = 0.0F;
        state.stretching = false;
        loudness = 0.0;
    }
    state.longRinging = ringing;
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
/// string's at the strike point, and pushes for the other half. Within a sample, one substep's
/// last half push and the next one's first are given together, so each substep pushes, turns and
/// finds the string's position in one pass over the modes. The hammer has left once it's no longer
/// squashing the felt and is moving back, or after `HammerCoeffs::maxSamples`.
///
/// The modes are worked in double precision within a sample and kept in single between samples,
/// as the rest of the time, so the sound doesn't depend on where the blocks split.
std::size_t renderStrike(StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes,
                         engine_core::KeySound out, Motion* motion, std::size_t recorded) noexcept {
    const HammerCoeffs& felt = coeffs.hammer;
    const double half = felt.step / 2.0;
    HammerState& hammer = state.hammer;
    std::array<double, maxModes> realValues{};
    std::array<double, maxModes> imagValues{};
    // The hot loop's arrays, unchecked: each holds `modes.size()`.
    const std::span<double> real = std::span(realValues).first(modes.size());
    const std::span<double> imag = std::span(imagValues).first(modes.size());
    const std::span<const StrikeModeCoeffs> each =
        std::span(coeffs.strikeModes).first(modes.size());
    const std::size_t count = modes.size();
    const std::size_t fours = count - (count % 4);
    std::size_t rendered = 0;
    while (rendered < out.body.size() && hammer.flying) {
        float sum = 0.0F;
        float left = 0.0F;
        float right = 0.0F;
        for (std::size_t n = 0; n < count; ++n) {
            real[n] = modes[n].cos;
            imag[n] = modes[n].sin;
            sum += modes[n].weight * modes[n].sin;
            left += modes[n].left * modes[n].sin;
            right += modes[n].right * modes[n].sin;
        }
        out.body[rendered] += sum;
        out.heard.left[rendered] += left;
        out.heard.right[rendered] += right;
        if (motion != nullptr) {
            for (std::size_t n = 0; n < std::min(modes.size(), recorded); ++n) {
                motion->at(n).at(rendered) += modes[n].sin;
            }
        }
        double squash = 0.0;
        // The push not yet given: the first substep's first half.
        double impulse = hammer.force * half;
        // One mode pushed by `impulse` and turned a substep; returns its part of the position.
        const auto step = [&](std::size_t n) {
            const StrikeModeCoeffs& mode = each[n];
            const double pushed = real[n] + (mode.push * impulse);
            const double turned = (pushed * mode.cosStep) - (imag[n] * mode.sinStep);
            imag[n] = (imag[n] * mode.cosStep) + (pushed * mode.sinStep);
            real[n] = turned;
            return mode.shape * imag[n];
        };
        for (std::size_t s = 0; s < felt.substeps; ++s) {
            hammer.speed -= impulse / felt.mass;
            // Four sums side by side, so no add waits on the one before it.
            double where0 = 0.0;
            double where1 = 0.0;
            double where2 = 0.0;
            double where3 = 0.0;
            for (std::size_t n = 0; n < fours; n += 4) {
                where0 += step(n);
                where1 += step(n + 1);
                where2 += step(n + 2);
                where3 += step(n + 3);
            }
            for (std::size_t n = fours; n < count; ++n) {
                where0 += step(n);
            }
            const double where = (where0 + where1) + (where2 + where3);
            hammer.position += hammer.speed * felt.step;
            squash = hammer.position - where;
            // Hysteretic: harder going in than coming out, by the felt's loss; never pulling. The
            // loss is a dashpot of c = K tau p x^(p - 1), worked out against the motion its own
            // push leaves (the hammer and the strings giving `give` to it): c v / (1 + c give dt).
            // So it stays stable however stiff the felt, where a step at a time it would ring once
            // c give dt passes 2, and converges to c v as the substeps shrink.
            const double squashed = squash > 0.0 ? std::pow(squash, felt.exponent) : 0.0;
            const double rate = (squashed - hammer.squashed) / felt.step;
            const double dashpot = squash > 0.0 ? felt.loss * felt.stiffness * felt.exponent *
                                                      (squashed / squash) * felt.give * felt.step
                                                : 0.0;
            hammer.force =
                std::max(0.0, felt.stiffness * (squashed + (felt.loss * rate / (1.0 + dashpot))));
            hammer.squashed = squashed;
            // This substep's last half, with the next one's first if there is one.
            impulse = hammer.force * (s + 1 < felt.substeps ? felt.step : half);
        }
        hammer.speed -= impulse / felt.mass;
        for (std::size_t n = 0; n < count; ++n) {
            modes[n].cos = static_cast<float>(real[n] + (each[n].push * impulse));
            modes[n].sin = static_cast<float>(imag[n]);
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
/// What it met, turned on over the strike as the shared motion turns, goes back as it came, by
/// the modes' even shares; the rest is what the hammer gave, shared out as its uneven push split
/// it (`UnisonModeCoeffs::struckRe`, step 9.1). (New settings mid-strike turn the shared motion
/// at a new rate from then on, which this takes as the whole strike's: a few milliseconds' error
/// in a part that has only just changed.)
void shareOut(StringState& state, const StringCoeffs& coeffs) noexcept {
    const std::size_t strings = coeffs.strings;
    const std::size_t partials = std::min(state.sharedCount, coeffs.modeCount);
    const auto turns =
        static_cast<double>(state.hammer.samples) * static_cast<double>(coeffs.hammer.substeps);
    for (std::size_t n = 0; n < partials; ++n) {
        const StrikeModeCoeffs& each = coeffs.strikeModes.at(n);
        const Complex turned =
            std::polar(std::pow(std::hypot(each.cosStep, each.sinStep), turns),
                       std::atan2(each.sinStep, each.cosStep) * turns) *
            Complex{static_cast<double>(state.metRe.at(n)), static_cast<double>(state.metIm.at(n))};
        const Complex given = Complex{static_cast<double>(state.shared.at(n).cos),
                                      static_cast<double>(state.shared.at(n).sin)} -
                              turned;
        for (std::size_t e = 0; e < strings; ++e) {
            ModeState& mode = state.modes.at((n * strings) + e);
            const UnisonModeCoeffs& share = coeffs.unisonModes.at((n * strings) + e);
            const Complex back = (Complex{share.shareRe, share.shareIm} * turned) +
                                 (Complex{share.struckRe, share.struckIm} * given);
            mode.cos = static_cast<float>(static_cast<double>(mode.cos) + back.real());
            mode.sin = static_cast<float>(static_cast<double>(mode.sin) + back.imag());
        }
    }
    state.metRe = {};
    state.metIm = {};
    state.shared = {};
    state.sharedCount = 0;
    state.ringingUnderHammer = false;
    state.decayChanged = true;
    state.loudness = loudnessOf(std::span(state.modes).first(state.soundingModes));
}

/// Renders `chunk`, all within one `chunkSize` stretch, while the hammer is off the string. With
/// `motion`, the modes before `recorded` add their displacements into it, from `offset` on, for
/// the stretch's drive.
///
/// The modes go to the mode kernel (mode_kernel.hpp) laid out side by side, each value in its own
/// array, so the CPU turns many of them at once: they don't depend on each other.
void renderFree(const StringState& state, const StringCoeffs& coeffs, std::span<ModeState> modes,
                engine_core::KeySound chunk, Motion* motion, std::size_t offset,
                std::size_t recorded) noexcept {
    const std::size_t count = modes.size();
    const std::size_t length = chunk.body.size();
    // Each filled for the first `count` modes before the kernel reads it.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-member-init)
    alignas(32) std::array<float, maxKeyModes> cos;
    alignas(32) std::array<float, maxKeyModes> sin;
    alignas(32) std::array<float, maxKeyModes> cosStep;
    alignas(32) std::array<float, maxKeyModes> sinStep;
    alignas(32) std::array<float, maxKeyModes> weight;
    alignas(32) std::array<float, maxKeyModes> left;
    alignas(32) std::array<float, maxKeyModes> right;
    // NOLINTEND(cppcoreguidelines-pro-type-member-init)
    alignas(32) std::array<float, chunkSize> sound{};
    alignas(32) std::array<float, chunkSize> soundLeft{};
    alignas(32) std::array<float, chunkSize> soundRight{};
    std::size_t firstHeard = count;
    std::size_t pushedEnd = 0;
    for (std::size_t m = 0; m < count; ++m) {
        const ModeState& mode = modes[m];
        const ModeCoeffs& turn = coeffs.modes[m];
        // The stretch turns it a little further (the glide); each step also shrinks the point by
        // the mode's decay. On a piano's strings the glide's extra turn is a few millionths of a
        // radian, so turning by it to first order is exact to well within single precision.
        // Scaled back onto the circle, the first-order turn is by atan(glide), so it never grows
        // the point, however far an odd design (a short, thick bar) stretches.
        const float glide = std::min(turn.glide * state.stretch, turn.maxGlide);
        const float scale = (state.released ? turn.releasedDecay : turn.heldDecay) /
                            std::sqrt(1.0F + (glide * glide));
        cos[m] = mode.cos;
        sin[m] = mode.sin;
        cosStep[m] = (turn.cosStep - (turn.sinStep * glide)) * scale;
        sinStep[m] = (turn.sinStep + (turn.cosStep * glide)) * scale;
        // Heard directly, it doesn't push on the board's modes as it rings: the board's answer
        // to it is what's heard (see `ModeState`).
        const bool heard = mode.left != 0.0F || mode.right != 0.0F;
        weight[m] = heard ? 0.0F : mode.weight;
        left[m] = mode.left;
        right[m] = mode.right;
        if (heard) {
            firstHeard = std::min(firstHeard, m);
        } else if (mode.weight != 0.0F) {
            pushedEnd = m + 1;
        }
    }
    // The kernel works whole groups of lanes: only the group where the two meet does both.
    const std::size_t heardFrom = firstHeard / modeLanes * modeLanes;
    const std::size_t pushedUntil = (pushedEnd + modeLanes - 1) / modeLanes * modeLanes;
    // Each traced mode's displacement at each sample, sample by sample: written by the kernel
    // before it's read.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
    alignas(32) std::array<float, chunkSize * maxKeyModes> trace;
    const std::size_t traced = motion != nullptr ? std::min(recorded, count) : 0;
    const kernel::Turn turn{.cos = cos.data(),
                            .sin = sin.data(),
                            .cosStep = cosStep.data(),
                            .sinStep = sinStep.data(),
                            .weight = weight.data(),
                            .count = count,
                            .length = length,
                            .sound = sound.data(),
                            .trace = trace.data(),
                            .traced = traced,
                            .left = left.data(),
                            .right = right.data(),
                            .soundLeft = soundLeft.data(),
                            .soundRight = soundRight.data(),
                            .heardFrom = heardFrom,
                            .pushedUntil = pushedUntil};
    if (coeffs.vectorUnit == engine_core::VectorUnit::Avx2) {
        kernel::turnAvx2(turn);
    } else {
        kernel::turnPlain(turn);
    }
    // Each partial's row takes its strings' displacements. The trace holds them sample by
    // sample and the rows partial by partial; turning one into the other is a transpose, which
    // compilers don't vectorise, so it costs about as much as turning the modes. (An explicitly
    // vectorised transpose could halve it, if the time is ever needed.)
    for (std::size_t m = 0; m < traced; ++m) {
        float* row = motion->at(m / coeffs.strings).data() + offset;
        for (std::size_t i = 0; i < length; ++i) {
            row[i] += trace[(i * traced) + m];
        }
    }
    for (std::size_t m = 0; m < count; ++m) {
        modes[m].cos = cos[m];
        modes[m].sin = sin[m];
    }
    for (std::size_t i = 0; i < length; ++i) {
        chunk.body[i] += sound[i];
    }
    if (heardFrom < count) {
        for (std::size_t i = 0; i < length; ++i) {
            chunk.heard.left[i] += soundLeft[i];
            chunk.heard.right[i] += soundRight[i];
        }
    }
}

/// Renders the longitudinal modes into `chunk`, driven by the stretch the partials' `motion`
/// over it makes (see `stretchString`), or ringing on undriven when `motion` is null.
///
/// Each mode's drive is summed over its pairs of partials by the mode kernel (mode_kernel.hpp),
/// several samples at once; then the modes, each a point turning on its circle, take it a sample
/// at a time, `longLanes` side by side.
void renderLongitudinal(StringState& state, const Motion* motion, engine_core::KeySound chunk,
                        engine_core::VectorUnit unit) noexcept {
    float loudest = 0.0F;
    const Longitudinal& longitudinal = state.longitudinal;
    const std::size_t length = chunk.body.size();
    // Each mode fills the samples it uses.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
    std::array<std::array<float, chunkSize>, maxLongModes> drive;
    for (std::size_t k = 1; k <= longitudinal.count; ++k) {
        auto& driving = drive.at(k - 1);
        if (motion == nullptr) {
            std::fill_n(driving.begin(), length, 0.0F);
            continue;
        }
        const LongModeCoeffs& mode = longitudinal.modes.at(k - 1);
        // The pairs k apart, twice over: n and n + k, and n + k and n.
        const kernel::Drive pairs{.rows = motion->front().data(),
                                  .stride = chunkSize,
                                  .k = k,
                                  .firstPair = mode.firstPair,
                                  .lastPair = mode.lastPair,
                                  .length = length,
                                  .driving = driving.data()};
        if (unit == engine_core::VectorUnit::Avx2) {
            kernel::driveAvx2(pairs);
        } else {
            kernel::drivePlain(pairs);
        }
    }
    std::array<float, chunkSize> sound{};
    std::array<float, chunkSize> soundLeft{};
    std::array<float, chunkSize> soundRight{};
    for (std::size_t group = 0; group < longitudinal.count; group += longLanes) {
        std::array<float, longLanes> re{};
        std::array<float, longLanes> im{};
        std::array<float, longLanes> poleRe{};
        std::array<float, longLanes> poleIm{};
        std::array<float, longLanes> rest{};
        std::array<float, longLanes> weight{};
        std::array<float, longLanes> left{};
        std::array<float, longLanes> right{};
        std::array<const float*, longLanes> driving{};
        const std::size_t lanes = std::min(longLanes, longitudinal.count - group);
        for (std::size_t lane = 0; lane < longLanes; ++lane) {
            // A lane past the last mode is silent, driven by the last one's drive times nothing.
            const std::size_t k = group + std::min(lane, lanes - 1);
            const LongModeCoeffs& mode = longitudinal.modes.at(k);
            const bool real = lane < lanes;
            re[lane] = real ? state.longModes.at(k).re : 0.0F;
            im[lane] = real ? state.longModes.at(k).im : 0.0F;
            poleRe[lane] = mode.poleRe;
            poleIm[lane] = mode.poleIm;
            rest[lane] = mode.rest;
            weight[lane] = real ? mode.weight : 0.0F;
            left[lane] = mode.left;
            right[lane] = mode.right;
            driving[lane] = drive.at(k).data();
        }
        for (std::size_t i = 0; i < length; ++i) {
            float sum = 0.0F;
            float toLeft = 0.0F;
            float toRight = 0.0F;
            std::array<float, longLanes> turned{};
            for (std::size_t lane = 0; lane < longLanes; ++lane) {
                const float x = driving[lane][i];
                turned[lane] = (re[lane] * poleRe[lane]) - (im[lane] * poleIm[lane]) + x;
                im[lane] = (im[lane] * poleRe[lane]) + (re[lane] * poleIm[lane]);
                const float force = weight[lane] * (im[lane] - (rest[lane] * x));
                sum += force;
                toLeft += left[lane] * force;
                toRight += right[lane] * force;
            }
            re = turned;
            sound[i] += sum;
            soundLeft[i] += toLeft;
            soundRight[i] += toRight;
        }
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            state.longModes.at(group + lane) = {.re = re[lane], .im = im[lane]};
        }
    }
    for (std::size_t i = 0; i < length; ++i) {
        chunk.body[i] += sound[i];
        chunk.heard.left[i] += soundLeft[i];
        chunk.heard.right[i] += soundRight[i];
        loudest = std::max(loudest, std::abs(sound[i]));
    }
    state.longPeak = std::max(state.longPeak, loudest);
}

} // namespace

namespace {

/// What `drive` (see `SympathyCoeffs`) could make the key push on its bridge, in newtons, once its
/// partials answer it fully.
double stirring(const SympathyCoeffs& sympathy, std::span<const float> drive) noexcept {
    double most = 0.0;
    const std::size_t partials = std::min(sympathy.partials, drive.size() / driveTerms);
    for (std::size_t n = 0; n < partials; ++n) {
        const float* terms = drive.data() + (n * driveTerms);
        most = std::max(most,
                        static_cast<double>(std::hypot(terms[0], terms[1]) * sympathy.hold.at(n)));
    }
    return most;
}

/// Each partial's shared motion's turn from the stretch's start to the end of the last piece of
/// it taken (`moveStrings`).
struct Turning {
    std::array<float, maxModes> re;
    std::array<float, maxModes> im;
};

/// Each partial takes what `drive` (see `SympathyCoeffs`) pushes on its shared motion over the
/// `length` samples of the stretch from `from` on, carried on to their end; at a chunk's end
/// (`ends`), it takes all it's been pushed since the modes were last put right, and shares it out
/// among its unison modes. A string at rest takes its weights, as a strike would give them, so
/// it's heard. Otherwise it carries it to the stretch's end, where the next takes it up. The
/// pieces of a stretch are taken in order, from its start. (Its loudness is left to the next time
/// the modes are put right: a push that could make it heard keeps it rendered till then.)
void moveStrings(StringState& state, const StringCoeffs& coeffs, std::span<const float> drive,
                 std::size_t from, std::size_t length, bool ends, Turning& turning) noexcept {
    const SympathyCoeffs& sympathy = coeffs.sympathy;
    const std::size_t strings = coeffs.strings;
    const std::size_t partials = std::min(sympathy.partials, coeffs.modeCount);
    if (ends && state.soundingModes < coeffs.renderedModes) {
        for (std::size_t i = state.soundingModes; i < coeffs.renderedModes; ++i) {
            const ModeCoeffs& mode = coeffs.modes.at(i);
            state.modes.at(i) = {.cos = 0.0F,
                                 .sin = 0.0F,
                                 .radius = 0.0F,
                                 .weight = mode.weight,
                                 .left = mode.weight * mode.left,
                                 .right = mode.weight * mode.right};
        }
        state.soundingModes = coeffs.renderedModes;
    }
    // Plain loops over the partials, side by side, so the compiler can vectorise them.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
    alignas(32) std::array<float, maxModes> pushedRe;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
    alignas(32) std::array<float, maxModes> pushedIm;
    // Turned on to the piece's end, p^end: a whole chunk on from the last piece, one more chunk's
    // turn; otherwise (at most the first and last pieces of a stretch) worked out afresh.
    if (from > 0 && length == chunkSize) {
        for (std::size_t n = 0; n < partials; ++n) {
            const float re =
                (turning.re[n] * sympathy.chunkRe[n]) - (turning.im[n] * sympathy.chunkIm[n]);
            turning.im[n] =
                (turning.re[n] * sympathy.chunkIm[n]) + (turning.im[n] * sympathy.chunkRe[n]);
            turning.re[n] = re;
        }
    } else {
        const auto end = static_cast<float>(from + length);
        for (std::size_t n = 0; n < partials; ++n) {
            const float fade = std::exp(-sympathy.decay[n] * end);
            const float angle = sympathy.turn[n] * end;
            turning.re[n] = fade * std::cos(angle);
            turning.im[n] = fade * std::sin(angle);
        }
    }
    const auto span = static_cast<float>(length);
    const float mid = static_cast<float>(from) + (0.5F * span);
    const bool driven = drive.size() >= partials * driveTerms;
    for (std::size_t n = 0; n < partials; ++n) {
        float gotRe = state.movedRe[n];
        float gotIm = state.movedIm[n];
        if (driven) {
            const float* terms = drive.data() + (n * driveTerms);
            gotRe += span * (terms[0] + (mid * (terms[2] + (mid * terms[4]))));
            gotIm += span * (terms[1] + (mid * (terms[3] + (mid * terms[5]))));
        }
        pushedRe[n] = (gotRe * turning.re[n]) - (gotIm * turning.im[n]);
        pushedIm[n] = (gotRe * turning.im[n]) + (gotIm * turning.re[n]);
    }
    state.moving = !ends;
    if (!ends) {
        std::copy_n(pushedRe.begin(), partials, state.movedRe.begin());
        std::copy_n(pushedIm.begin(), partials, state.movedIm.begin());
        return;
    }
    for (std::size_t n = 0; n < partials; ++n) {
        if (sympathy.push[n] == 0.0F) {
            continue;
        }
        for (std::size_t e = 0; e < strings; ++e) {
            ModeState& mode = state.modes[(n * strings) + e];
            const UnisonModeCoeffs& unison = coeffs.unisonModes[(n * strings) + e];
            const auto shareRe = static_cast<float>(unison.shareRe);
            const auto shareIm = static_cast<float>(unison.shareIm);
            mode.cos += (shareRe * pushedRe[n]) - (shareIm * pushedIm[n]);
            mode.sin += (shareRe * pushedIm[n]) + (shareIm * pushedRe[n]);
            mode.radius = std::sqrt((mode.cos * mode.cos) + (mode.sin * mode.sin));
        }
    }
    std::fill_n(state.movedRe.begin(), partials, 0.0F);
    std::fill_n(state.movedIm.begin(), partials, 0.0F);
}

} // namespace

StringKey renderAdd(StringKey key, engine_core::KeySound out) noexcept {
    // Mutation on purpose: this is the per-sample hot loop, so it updates a local copy of the
    // state in place and returns it at the end.
    StringState& state = key.state;
    const StringCoeffs& coeffs = key.coeffs;
    auto modes = std::span(state.modes).first(state.soundingModes);
    const bool pushed = !out.drive.empty() && coeffs.sympathy.partials > 0;
    const bool stirs = pushed && stirring(coeffs.sympathy, out.drive) >= coeffs.silenceThreshold;
    // The partials whose motion the drive takes, and the modes that record it: whole groups, so
    // the rows a chunk fills reach a little past them.
    const std::size_t strings = coeffs.strings;
    const std::size_t driving = std::min(maxModes, state.longitudinal.partials);
    const std::size_t recorded = (driving * strings + modeLanes - 1) / modeLanes * modeLanes;
    const std::size_t rows = std::min(maxModes, (recorded + strings - 1) / strings);
    // Only the rows a chunk fills are cleared, and only when the stretch drives the longitudinal
    // modes: clearing all of it every block would cost the quiet keys too.
    Motion motion;   // NOLINT(cppcoreguidelines-pro-type-member-init)
    Turning turning; // NOLINT(cppcoreguidelines-pro-type-member-init)

    // Chunks end every `chunkSize` samples of the string's own count, wherever the blocks split,
    // and that's when the modes are put back on their circles (see `trueUp`). So the sound doesn't
    // depend on how it's cut into blocks: a live render and an offline one match sample for
    // sample.
    const auto part = [](engine_core::KeySound sound, std::size_t from, std::size_t count) {
        return engine_core::KeySound{.body = sound.body.subspan(from, count),
                                     .heard = sound.heard.subspan(from, count),
                                     .drive = {}};
    };
    for (std::size_t start = 0; start < out.body.size();) {
        const std::size_t length = std::min(chunkSize - state.sinceTrued, out.body.size() - start);
        const engine_core::KeySound chunk = part(out, start, length);
        const std::size_t from = start;
        start += length;
        state.sinceTrued += length;
        // The stretch drives the longitudinal modes while the hammer is on the string, where the
        // string swings furthest, and after it while it's heard (see `trueUp`).
        const bool driven =
            state.longitudinal.count > 0 && (state.hammer.flying || state.stretching);
        Motion* moving = nullptr;
        if (driven) {
            for (std::size_t n = 0; n < rows; ++n) {
                std::fill_n(motion.at(n).begin(), length, 0.0F);
            }
            moving = &motion;
        }
        const auto ringOn = [&](engine_core::KeySound some, std::size_t offset) {
            renderFree(state, coeffs, modes, some, moving, offset, recorded);
        };
        std::size_t struck = 0;
        if (state.hammer.flying) {
            // The hammer works on the strings' shared motion; what's left in the modes rings on
            // alongside, and takes the shared motion back once the hammer has left.
            const auto shared = std::span(state.shared).first(state.sharedCount);
            struck = renderStrike(state, coeffs, shared, chunk, moving, driving);
            if (state.ringingUnderHammer) {
                ringOn(part(chunk, 0, struck), 0);
            }
            if (!state.hammer.flying) {
                shareOut(state, coeffs);
            }
        }
        ringOn(part(chunk, struck, length - struck), struck);
        if (driven || state.longRinging) {
            renderLongitudinal(state, moving, chunk, coeffs.vectorUnit);
            state.longRinging = true;
        }
        const bool ends = state.sinceTrued == chunkSize;
        if (ends) {
            // Only a push that could make the string heard keeps it from falling silent.
            state.stirred = stirs;
            trueUp(state, coeffs, modes);
        }
        if (pushed || state.moving) {
            moveStrings(state, coeffs, out.drive, from, length, ends, turning);
            modes = std::span(state.modes).first(state.soundingModes);
        }
    }
    return key;
}

bool undamped(const StringKey& key) noexcept {
    return !key.state.released || !key.coeffs.sympathy.damper;
}

bool stirred(const StringKey& key, std::span<const float> drive) noexcept {
    return undamped(key) && stirring(key.coeffs.sympathy, drive) >= key.coeffs.silenceThreshold;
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
        const ModeState& kept = state.modes.at(n * was);
        for (std::size_t e = 0; e < strings; ++e) {
            const UnisonModeCoeffs& share = coeffs.unisonModes.at((n * strings) + e);
            const auto cos = static_cast<float>((share.shareRe * re) - (share.shareIm * im));
            const auto sin = static_cast<float>((share.shareRe * im) + (share.shareIm * re));
            moved.at((n * strings) + e) = {.cos = cos,
                                           .sin = sin,
                                           .radius = std::hypot(cos, sin),
                                           .weight = kept.weight,
                                           .left = kept.left,
                                           .right = kept.right};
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
    // A hammer on the string keeps its last x^p for the felt's loss: under a new exponent, the
    // same squash x to the new power, or the loss would read the change as a sudden squash.
    if (state.hammer.flying && state.hammer.squashed > 0.0 &&
        fresh.coeffs.hammer.exponent != before.hammer.exponent) {
        state.hammer.squashed =
            std::pow(state.hammer.squashed, fresh.coeffs.hammer.exponent / before.hammer.exponent);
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
