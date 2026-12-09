// Engine-correctness tests for the unisons (step 5.2): each key's one, two or three strings,
// tuned apart and coupled through the bridge. The unison modes are checked against the coupled
// strings worked out directly, and the keys' sound for the two-stage decay and the beats the
// detuning gives (Weinreich, "Coupled piano strings", JASA 62(6), 1977). How it sounds against
// real pianos is measured by the sound-quality tests in analysis/tests/test_sound.py.

#include "harness.hpp"

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;

/// Each key's bridge point on the built-in board.
const models::KeyBridge& bridgeOf(int note) {
    static const models::KeyBridges bridges = pianolab::testing::builtInBridges();
    return bridges.at(static_cast<std::size_t>(note - pianolab::engine_core::lowestNote));
}

/// `models::decayRate` on the built-in board.
double decayOnBoard(const models::StringConfig& config, int note, double pitch, int number) {
    return models::decayRate(config, note, pitch, number, bridgeOf(note));
}

/// The bridge's share for partial `number` of `note`'s strings tuned to `pitch`: their tension
/// over their length, times the board's mobility at their bridge point at the partial's frequency,
/// as the strings feel it (`feltMobility`).
std::complex<double> shareOf(const models::StringConfig& config, int note, double pitch,
                             int number) {
    const double length = pianolab::engine_core::curveAt(config.length, note) / 1000.0;
    const double frequency =
        pitch * models::partialRatio(number, models::inharmonicity(config, note, pitch));
    return models::tension(config, note, pitch) / length *
           models::feltMobility(bridgeOf(note), frequency);
}

/// `models::unison` on the built-in board, struck as `weights` has it.
models::Unison
unisonOnBoard(const models::StringConfig& config, int note, double pitch, int number,
              const std::array<double, models::maxStrings>& weights = models::evenStrike) {
    return models::unison(config, note, pitch, number, bridgeOf(note), weights);
}
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using Complex = std::complex<double>;

using models::testing::sampleRate;
constexpr int a4 = 69;
constexpr int c4 = 60;
constexpr int d4 = 62;
/// A1: one of the concert grand's two-string keys.
constexpr int a1 = 33;

std::size_t seconds(double s) {
    return static_cast<std::size_t>(std::lround(s * sampleRate));
}

const models::StringKey& stringKey(const models::StringKeyboard& keyboard, int note) {
    return std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(note - ec::lowestNote)));
}

/// A bridge that doesn't give: on it, a string loses only what it loses itself.
models::KeyBridge rigid() {
    models::KeyBridge bridge;
    bridge.upTo = std::numeric_limits<double>::infinity();
    return bridge;
}

/// The strings of partial `number` of `note`'s key, tuned to `pitch`, worked out directly: each
/// string's displacement x_i (as a complex amplitude) obeys x_i' = d_i x_i - b sum x_j - q, d_i its
/// own -loss + i omega and b the bridge's share, less the board's mode nearest ringing with them,
/// which is worked out with them: its motion q obeys q' = p q + g sum x_j, p its pole and g the
/// strings' T / L times its residue (`models::resonance`). Each string starts at its weight in
/// `weights` (a strike's push, split as the hammer splits it; all 1, alike), the board at rest;
/// returns the strings' average at each of `times`, in seconds, by fourth-order Runge-Kutta in
/// small steps, turning with the strings' average frequency so the steps stay small beside what
/// changes.
std::vector<Complex>
coupledStrings(const models::StringConfig& config, int note, double pitch, int number,
               std::span<const double> times,
               const std::array<double, models::maxStrings>& weights = models::evenStrike) {
    const std::size_t strings = models::stringCount(config, note);
    const auto offsets = models::unisonOffsets(config, note);
    Complex bridge = shareOf(config, note, pitch, number);
    const double b = models::inharmonicity(config, note, pitch);
    const double frequency = pitch * models::partialRatio(number, b);
    // The board's mode, taken out of the bridge's share.
    Complex pole{};
    Complex strength{};
    if (const auto mode = models::resonance(bridgeOf(note), frequency)) {
        pole = mode->pole;
        strength = models::tension(config, note, pitch) /
                   (pianolab::engine_core::curveAt(config.length, note) / 1000.0) * mode->residue;
        bridge -= strength / (Complex{0.0, 2.0 * std::numbers::pi * frequency} - pole);
    }
    // Each string's own loss, as the key's (the strings are a cent or two apart, which moves it by
    // well under a thousandth).
    const double own = models::decayRate(config, note, pitch, number, rigid());
    std::vector<Complex> d;
    for (std::size_t i = 0; i < strings; ++i) {
        const double f =
            pitch * std::exp2(offsets.at(i) / 1200.0) * models::partialRatio(number, b);
        d.emplace_back(-own, 2.0 * std::numbers::pi * f);
    }
    Complex centre{};
    for (const Complex di : d) {
        centre += di;
    }
    centre /= static_cast<double>(strings);
    // The strings, then the board's mode.
    const auto slope = [&](const std::vector<Complex>& x) {
        Complex sum{};
        for (std::size_t i = 0; i < strings; ++i) {
            sum += x[i];
        }
        std::vector<Complex> dx(x.size());
        for (std::size_t i = 0; i < strings; ++i) {
            dx[i] = ((d[i] - centre) * x[i]) - (bridge * sum) - x[strings];
        }
        dx[strings] = ((pole - centre) * x[strings]) + (strength * sum);
        return dx;
    };
    const auto plus = [](std::vector<Complex> x, const std::vector<Complex>& dx, double h) {
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] += h * dx[i];
        }
        return x;
    };
    constexpr double step = 1e-4;
    std::vector<Complex> x;
    x.reserve(strings + 1);
    for (std::size_t i = 0; i < strings; ++i) {
        x.emplace_back(weights.at(i), 0.0);
    }
    x.emplace_back();
    double t = 0.0;
    std::vector<Complex> result;
    for (const double until : times) {
        while (t < until - (step / 2.0)) {
            const auto k1 = slope(x);
            const auto k2 = slope(plus(x, k1, step / 2.0));
            const auto k3 = slope(plus(x, k2, step / 2.0));
            const auto k4 = slope(plus(x, k3, step));
            for (std::size_t i = 0; i < x.size(); ++i) {
                x[i] += step / 6.0 * (k1[i] + (2.0 * k2[i]) + (2.0 * k3[i]) + k4[i]);
            }
            t += step;
        }
        Complex mean{};
        for (std::size_t i = 0; i < strings; ++i) {
            mean += x[i];
        }
        result.push_back(std::exp(centre * t) * mean / static_cast<double>(strings));
    }
    return result;
}

/// The strings' average at `t` seconds after a push of 1, from the unison's modes: split evenly,
/// or with `struck`, as the hammer's weights split it.
Complex fromModes(const models::Unison& unison, double t, bool struck = false) {
    Complex sum{};
    for (std::size_t e = 0; e < unison.count; ++e) {
        const models::UnisonMode& mode = unison.modes.at(e);
        const Complex lambda{-mode.decayRate, 2.0 * std::numbers::pi * mode.frequency};
        const Complex share =
            struck ? Complex{mode.struckRe, mode.struckIm} : Complex{mode.shareRe, mode.shareIm};
        sum += share * std::exp(lambda * t);
    }
    return sum;
}

/// The shares of `unison`'s modes, added up: even, or with `struck`, the hammer's.
Complex shares(const models::Unison& unison, bool struck = false) {
    Complex sum{};
    for (std::size_t e = 0; e < unison.count; ++e) {
        const models::UnisonMode& mode = unison.modes.at(e);
        sum += struck ? Complex{mode.struckRe, mode.struckIm} : Complex{mode.shareRe, mode.shareIm};
    }
    return sum;
}

/// The test configuration strung as the built-in piano, with one partial a string (each key's
/// strings then sound pure sines), and its strings `detune` cents apart.
models::PianoConfig sineUnisons(double detune) {
    models::PianoConfig config = models::testing::unisonConfig();
    config.string.detail = 1;
    config.string.unisonDetune = {{ec::lowestNote, detune}};
    return config;
}

/// `note` struck at full velocity and held for `s` seconds, with `config`.
std::vector<float> held(const models::PianoConfig& config, int note, double s) {
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, note, 1.0F)};
    auto out = models::testing::renderBridge(keyboard, events, seconds(s));
    CHECK(keyboard.diagnostics.total == 0);
    return out;
}

/// The envelope of `samples`: the peak of each `window`-second stretch.
std::vector<double> envelope(std::span<const float> samples, double window) {
    const std::size_t size = seconds(window);
    std::vector<double> result;
    for (std::size_t start = 0; start + size <= samples.size(); start += size) {
        float top = 0.0F;
        for (const float sample : samples.subspan(start, size)) {
            top = std::max(top, std::abs(sample));
        }
        result.push_back(static_cast<double>(top));
    }
    return result;
}

/// How fast the envelope falls between `from` and `to` seconds, in dB per second, from the
/// straight line through its levels in decibels.
double fall(std::span<const double> env, double window, double from, double to) {
    double n = 0.0;
    double st = 0.0;
    double sl = 0.0;
    double stt = 0.0;
    double stl = 0.0;
    for (std::size_t i = 0; i < env.size(); ++i) {
        const double t = (static_cast<double>(i) + 0.5) * window;
        if (t < from || t > to) {
            continue;
        }
        const double level = 20.0 * std::log10(env[i]);
        n += 1.0;
        st += t;
        sl += level;
        stt += t * t;
        stl += t * level;
    }
    return -((n * stl) - (st * sl)) / ((n * stt) - (st * st));
}

} // namespace

// --- The unison's modes
// --------------------------------------------------------------------------------

TEST_CASE("a key's strings move as its unison's modes, which share out the strings' average") {
    // Worked out directly, the strings and the board's mode nearest ringing with them: the modes
    // follow them once the board's own mode, which isn't rendered, has rung out (a few tenths of
    // a second). Clear of the board's modes, to within a percent. Some partials are on one of
    // them (A1's 1st, 2nd and 5th, middle C's 1st and 2nd, A4's 1st and 2nd, on the scalloped
    // board since 9.3), where a string and the mode ring as one, as two modes a hair apart that
    // beat; the board's is folded into the string's (`models::unison`), which can't beat, so there
    // they're checked once the beating has died down, at 2.5 s, to within 7%: the built-in
    // board's modes, as damped as a real board's (0.023 since 9.3), ring a few tenths of a second.
    for (const double detune : {1.0, 8.0}) {
        models::StringConfig config;
        config.unisonDetune = {{ec::lowestNote, detune}};
        for (const int note : {a1, c4, a4, 100}) {
            const double pitch = ec::equalTemperament(note, 440.0);
            for (const int number : {1, 2, 5, 12}) {
                INFO("detune " << detune << ", note " << note << ", partial " << number);
                const models::Unison unison = unisonOnBoard(config, note, pitch, number);
                CHECK(unison.count == models::stringCount(config, note));
                CHECK_THAT(shares(unison).real(), WithinAbs(1.0, 1e-9));
                CHECK_THAT(shares(unison).imag(), WithinAbs(0.0, 1e-9));
                const bool onMode = (note == a1 && (number <= 2 || number == 5)) ||
                                    ((note == c4 || note == a4) && number <= 2);
                const double near = onMode ? 0.07 : 0.01;
                const auto times = onMode ? std::vector{2.5} : std::vector{0.3, 1.0, 2.5};
                const auto exact = coupledStrings(config, note, pitch, number, times);
                for (std::size_t i = 0; i < times.size(); ++i) {
                    INFO("at " << times.at(i) << " s");
                    CHECK(std::abs(fromModes(unison, times.at(i)) - exact[i]) < near);
                }
                // Struck unevenly (step 9.1), 30% between strings: the shares of the hammer's
                // push add up to it too, and follow the strings as they move apart.
                models::HammerConfig hammer;
                hammer.unevenness = {{ec::lowestNote, 30.0}};
                const auto weights = models::strikeWeights(hammer, unison.count, note);
                const models::Unison struck = unisonOnBoard(config, note, pitch, number, weights);
                CHECK_THAT(shares(struck, true).real(), WithinAbs(1.0, 1e-9));
                CHECK_THAT(shares(struck, true).imag(), WithinAbs(0.0, 1e-9));
                const auto moved = coupledStrings(config, note, pitch, number, times, weights);
                for (std::size_t i = 0; i < times.size(); ++i) {
                    INFO("struck unevenly, at " << times.at(i) << " s");
                    CHECK(std::abs(fromModes(struck, times.at(i), true) - moved[i]) < near);
                }
            }
        }
    }
}

TEST_CASE("a hammer that strikes its strings evenly shares its push out as the bridge does") {
    // With even weights the hammer's shares are the even ones: the strike is as it was before 9.1.
    const models::StringConfig config;
    for (const int note : {a1, c4, a4}) {
        const double pitch = ec::equalTemperament(note, 440.0);
        for (const int number : {1, 3, 8}) {
            INFO("note " << note << ", partial " << number);
            const models::Unison unison = unisonOnBoard(config, note, pitch, number);
            for (std::size_t e = 0; e < unison.count; ++e) {
                const models::UnisonMode& mode = unison.modes.at(e);
                CHECK_THAT(mode.struckRe, WithinAbs(mode.shareRe, 1e-12));
                CHECK_THAT(mode.struckIm, WithinAbs(mode.shareIm, 1e-12));
            }
        }
    }
}

TEST_CASE("strings moving together lose to the bridge once for each string") {
    // Tuned alike, a key's strings only ever move together, as one mode losing the bridge's share
    // k times over (Weinreich 1977): a single string's own decay, and the bridge's share k - 1
    // times more, to within a percent (the board gives a little differently where they ring).
    // Clear of the board's modes, where it gives evenly across the strings' small spread: D3 (since
    // 9.3's scalloped ribs, A4's fundamental lies near the 418 Hz mode, and the middle's modes are
    // close enough together that its mobility sways more than a percent across them).
    models::StringConfig config;
    config.unisonDetune = {{ec::lowestNote, 0.01}};
    constexpr int note = 50;
    const double pitch = ec::equalTemperament(note, 440.0);
    const Complex bridge = shareOf(config, note, pitch, 1);
    const models::Unison unison = unisonOnBoard(config, note, pitch, 1);
    CHECK_THAT(unison.sharedDecayRate,
               WithinRel(decayOnBoard(config, note, pitch, 1) + (2.0 * bridge.real()), 0.01));
    // Struck, they barely drift apart in a second: the strings' average falls at that pace.
    const double t = 1.0;
    CHECK_THAT(std::abs(fromModes(unison, t)),
               WithinRel(std::exp(-unison.sharedDecayRate * t), 0.01));
}

TEST_CASE("on the board, every key is tuned so its struck unison sounds at its pitch") {
    // Even where its first partial meets one of the board's modes (A1 on the 54.5 Hz one), where
    // the sound moves less than the strings as they're tuned.
    const models::StringConfig strings;
    const auto bridges = pianolab::testing::builtInBridges(strings);
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, strings, bridges);
    double worst = 0.0;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const auto key = static_cast<std::size_t>(note - ec::lowestNote);
        const double pitch = pitches.at(key);
        const double tuned = models::tunedOnBoard(strings, note, pitch, bridges.at(key));
        const double sounds =
            models::unison(strings, note, tuned, 1, bridges.at(key)).sharedFrequency;
        worst = std::max(worst, std::abs(1200.0 * std::log2(sounds / pitch)));
    }
    // In cents. A fixed few steps left one key 9.9 cents off.
    CHECK(worst < 1e-6);
}

TEST_CASE("near an exceptional point, the unison's modes stay renderable and right") {
    // F1's two strings (clear of the board's modes: A1's, until 9.3, now lie on its 54.5 Hz one),
    // tuned apart by about what the bridge takes from each, have two modes that nearly coincide and
    // nearly cancel. Swept finely across that point, no share grows past 8 and the modes still give
    // the strings' motion, within what moving the detune a little changes.
    constexpr int f1 = 29;
    models::StringConfig config;
    const double pitch = ec::equalTemperament(f1, 440.0);
    // The bridge's resistance: its springiness moves both strings alike.
    const double bridge = shareOf(config, f1, pitch, 1).real();
    // The strings' frequencies half the bridge's share apart each way of their average.
    const double exceptional =
        1200.0 * std::log2(1.0 + (2.0 * bridge / (2.0 * std::numbers::pi * pitch)));
    // The strings' offsets are drawn (`unisonOffsets`): the setting that puts these two that far
    // apart.
    config.unisonDetune = {{ec::lowestNote, 1.0}};
    const auto drawn = models::unisonOffsets(config, f1);
    const double gap = std::abs(drawn.at(1) - drawn.at(0));
    REQUIRE(gap > 0.1);
    for (int j = -20; j <= 20; ++j) {
        const double detune = exceptional / gap * (1.0 + (j * 2e-4));
        config.unisonDetune = {{ec::lowestNote, detune}};
        INFO("detune " << detune << " cents");
        const models::Unison unison = unisonOnBoard(config, f1, pitch, 1);
        double largest = 0.0;
        for (std::size_t e = 0; e < unison.count; ++e) {
            largest = std::max(largest,
                               std::hypot(unison.modes.at(e).shareRe, unison.modes.at(e).shareIm));
        }
        CHECK(largest <= 8.0);
        CHECK_THAT(shares(unison).real(), WithinAbs(1.0, 1e-9));
        const std::array times{0.3, 1.0, 3.0};
        const auto exact = coupledStrings(config, f1, pitch, 1, times);
        for (std::size_t i = 0; i < times.size(); ++i) {
            INFO("at " << times.at(i) << " s");
            CHECK(std::abs(fromModes(unison, times.at(i)) - exact[i]) < 0.03);
        }
    }
}

// --- How many strings
// --------------------------------------------------------------------------------

TEST_CASE("each key has the strings its piano's scale gives it") {
    for (const auto& scale : models::stringScales) {
        INFO(scale.name);
        models::PianoConfig config = models::testing::unisonConfig();
        config.string.strings = models::stringsCurve(scale);
        const auto keyboard = models::testing::makeTestKeyboard(config);
        std::size_t total = 0;
        for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
            const auto key = static_cast<std::size_t>(note - ec::lowestNote);
            const std::size_t expected = key < scale.singleStrings                         ? 1
                                         : key < scale.singleStrings + scale.doubleStrings ? 2
                                                                                           : 3;
            INFO("note " << note);
            CHECK(models::stringCount(config.string, note) == expected);
            CHECK(stringKey(keyboard, note).coeffs.strings == expected);
            total += expected;
        }
        // The totals the sources give: the Steinway D's 243 and the B's 236.
        if (scale.name == "concertGrand") {
            CHECK(total == 243);
        } else if (scale.name == "smallerGrand") {
            CHECK(total == 236);
        }
    }
}

TEST_CASE("each key's strings are tuned and struck a little unevenly, its own way every time") {
    // Step 9.1: drawn once a key from a fixed seed, so every render is the same, within 1.5 times
    // the setting of the pitch (or of an even share), two of a key's strings about the setting
    // apart on average across the keyboard, and no two keys alike.
    models::StringConfig strings;
    strings.unisonDetune = {{ec::lowestNote, 2.0}};
    models::HammerConfig hammer;
    hammer.unevenness = {{ec::lowestNote, 20.0}};
    double detuned = 0.0;
    double uneven = 0.0;
    double pairs = 0.0;
    std::array<double, models::maxStrings> before{};
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        INFO("note " << note);
        const std::size_t count = models::stringCount(strings, note);
        const auto offsets = models::unisonOffsets(strings, note);
        const auto weights = models::strikeWeights(hammer, count, note);
        CHECK(offsets == models::unisonOffsets(strings, note));
        CHECK(weights == models::strikeWeights(hammer, count, note));
        if (count > 1) {
            CHECK(offsets != before);
            before = offsets;
        }
        double sum = 0.0;
        for (std::size_t i = 0; i < models::maxStrings; ++i) {
            if (i >= count) {
                CHECK(offsets.at(i) == 0.0);
                CHECK(weights.at(i) == 0.0);
                continue;
            }
            CHECK(std::abs(offsets.at(i)) <= 3.0);
            CHECK(weights.at(i) > 0.6);
            CHECK(weights.at(i) < 1.4);
            sum += weights.at(i);
            for (std::size_t j = 0; j < i; ++j) {
                detuned += std::abs(offsets.at(i) - offsets.at(j));
                uneven += std::abs(weights.at(i) - weights.at(j));
                pairs += 1.0;
            }
        }
        CHECK_THAT(sum, WithinAbs(static_cast<double>(count), 1e-12));
        if (count == 1) {
            CHECK(offsets.at(0) == 0.0);
            CHECK(weights.at(0) == 1.0);
        }
    }
    CHECK_THAT(detuned / pairs, WithinRel(2.0, 0.15));
    CHECK_THAT(uneven / pairs, WithinRel(0.2, 0.15));
    // At its least, 0.01%, a hammer strikes evenly to a hundredth of a percent.
    hammer.unevenness = {{ec::lowestNote, 0.01}};
    for (const double weight : models::strikeWeights(hammer, 3, c4)) {
        CHECK_THAT(weight, WithinAbs(1.0, 2e-4));
    }
}

TEST_CASE("any stringing can be drawn, in whole strings") {
    models::StringConfig config;
    // Three strings in the bass falling to one in the treble: the curve passes through fractions
    // between its points, which round to whole strings, from 3 down to 1 and never back up.
    config.strings = {{ec::lowestNote, 3.0}, {ec::highestNote, 1.0}};
    std::size_t previous = 3;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const std::size_t strings = models::stringCount(config, note);
        INFO("note " << note);
        CHECK(strings <= previous);
        previous = strings;
    }
    CHECK(models::stringCount(config, ec::lowestNote) == 3);
    CHECK(models::stringCount(config, ec::highestNote) == 1);
    CHECK(models::stringCount(config, 64) == 2);
    // A point between whole strings isn't valid: it's put back to the built-in stringing.
    models::PianoConfig drawn;
    drawn.string.strings = {{ec::lowestNote, 1.0}, {60, 2.5}};
    const auto fixed = models::validate(drawn);
    REQUIRE(fixed.errors.size() == 1);
    CHECK(fixed.errors.front().message.contains("isn't a whole number"));
    CHECK(fixed.config->string.strings == models::StringConfig{}.strings);
}

// --- How a unison sounds
// --------------------------------------------------------------------------------

TEST_CASE("a struck unison falls fast at first, then rings on; a single string falls evenly") {
    constexpr double window = 0.02;
    // D4's three strings, a cent apart on average (they drew 0.41, -0.40 and 0.95 cents from its
    // pitch, `unisonOffsets`): the strings start together and push hard on the bridge, then
    // drift apart and ring on. Moving together they lose what each loses itself and three times
    // the bridge's share, so the first fall is near that. (Two strings drawn close, as C4's are,
    // 0.38 cents apart, stay together for seconds, and their fall slows later.)
    const auto three = envelope(held(sineUnisons(1.0), d4, 6.0), window);
    const double first = fall(three, window, 0.05, 0.6);
    const double later = fall(three, window, 4.0, 6.0);
    CHECK(first > 2.0 * later);
    // One string a key falls at one pace.
    models::PianoConfig single = models::testing::testConfig();
    single.string.detail = 1;
    const auto one = envelope(held(single, c4, 6.0), window);
    CHECK_THAT(fall(one, window, 0.05, 0.6), WithinRel(fall(one, window, 4.0, 6.0), 0.05));
}

TEST_CASE("a perfect unison doesn't beat and dies sooner; a detuned one beats and rings on") {
    constexpr double window = 0.02;
    // C5, where the board takes most of what its strings lose (near its 529 Hz mode: since 9.3's
    // scalloped ribs D4 lies between modes, where the board takes too little to show it).
    constexpr int c5 = 72;
    const auto perfect = envelope(held(sineUnisons(0.01), c5, 4.0), window);
    const auto tuned = envelope(held(sineUnisons(1.0), c5, 4.0), window);
    const auto honkyTonk = envelope(held(sineUnisons(8.0), a4, 4.0), window);
    // Perfectly in tune, the strings never drift apart: the envelope only falls, over its first
    // 100 dB. (Below that, about to fall silent, the hundredth of a cent between them shows.)
    for (std::size_t i = 10; i < perfect.size() && perfect[i - 1] > 1e-5 * perfect[0]; ++i) {
        INFO("at " << static_cast<double>(i) * window << " s");
        CHECK(perfect[i] <= perfect[i - 1] * 1.001);
    }
    // A cent apart, the strings drift apart and ring on, louder by 4 s.
    CHECK(tuned.back() > 2.0 * perfect.back());
    // Honky-tonk beats fast: A4's strings 8 cents apart beat about twice a second (2.0 Hz between
    // neighbours, 4.1 Hz between the outer two), so its envelope rises and falls again and again.
    std::size_t swells = 0;
    for (std::size_t i = 25; i + 1 < honkyTonk.size(); ++i) {
        if (honkyTonk[i] > honkyTonk[i - 1] && honkyTonk[i] >= honkyTonk[i + 1]) {
            ++swells;
        }
    }
    CHECK(swells >= 5);
    CHECK(swells <= 20);
}

// --- Correctness with unisons
// --------------------------------------------------------------------------------

TEST_CASE("unisons don't depend on how the sound is cut into blocks") {
    const auto render = [](std::size_t maxBlock) {
        models::PianoConfig config = models::testing::unisonConfig();
        config.render.maxBlock = maxBlock;
        auto keyboard = models::testing::makeTestKeyboard(config);
        // A re-strike of a ringing unison, too: the hammer meets the strings mid-swing.
        const std::array events{ec::noteOn(0, a1, 1.0F), ec::noteOn(1001, a4, 0.7F),
                                ec::noteOn(seconds(0.2), a4, 1.0F), ec::noteOff(seconds(0.3), a1)};
        return models::testing::renderBridge(keyboard, events, seconds(0.5));
    };
    CHECK(render(256) == render(37));
}

TEST_CASE("a ringing unison takes a new number of strings without a click") {
    auto keyboard = models::testing::makeTestKeyboard(sineUnisons(1.0));
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    auto out = models::testing::renderBridge(keyboard, events, seconds(0.3));
    const float before = out.back();
    models::PianoConfig one = sineUnisons(1.0);
    one.string.strings = {{ec::lowestNote, 1.0}};
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(one));
    CHECK(stringKey(keyboard, a4).coeffs.strings == 1);
    const auto after = models::testing::renderBridge(keyboard, {}, seconds(0.2));
    // The sound carries on from where it was: a smooth sine moves by at most 2 pi f / SR times
    // its size from one sample to the next.
    const double limit = 2.0 * std::numbers::pi * 440.0 / sampleRate *
                         models::testing::struckPeak(sineUnisons(1.0), a4);
    CHECK(std::abs(after.front() - before) < 2.0 * limit);
    float steepest = 0.0F;
    for (std::size_t i = 1; i < after.size(); ++i) {
        steepest = std::max(steepest, std::abs(after[i] - after[i - 1]));
    }
    CHECK(steepest < 2.0 * limit);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("the losses table takes every key's partials apart, struck as the piano strikes them") {
    const auto valid = models::validate(models::testing::unisonConfig());
    const auto table = models::lossesTable(valid.config, &pianolab::testing::builtInBoard());
    REQUIRE(table.size() == ec::keyCount);
    for (const auto& key : table) {
        INFO("note " << key.note);
        REQUIRE(key.partials.size() == std::size_t{models::partialsTakenApart});
        for (std::size_t n = 1; n < key.partials.size(); ++n) {
            CHECK(key.partials.at(n).frequency > key.partials.at(n - 1).frequency);
        }
    }
    CHECK(table.front().note == ec::lowestNote);
    CHECK(table.back().note == ec::highestNote);
    // A4's three strings, clear of the board's modes, struck together: each loses what it loses
    // itself, and the bridge's share once for each string.
    const auto& keyA4 = table.at(static_cast<std::size_t>(a4 - ec::lowestNote));
    for (const std::size_t n : {0U, 1U}) {
        INFO("partial " << n + 1);
        const auto& own = keyA4.partials.at(n).ownString;
        CHECK_THAT(keyA4.partials.at(n).struck,
                   WithinRel(own.air + own.steel + own.heat + (3.0 * own.bridge), 0.05));
    }
}
