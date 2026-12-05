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
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using Complex = std::complex<double>;

using models::testing::sampleRate;
constexpr int a4 = 69;
constexpr int c4 = 60;
/// A1: one of the concert grand's two-string keys.
constexpr int a1 = 33;

std::size_t seconds(double s) {
    return static_cast<std::size_t>(std::lround(s * sampleRate));
}

const models::StringKey& stringKey(const models::PianoKeyboard& keyboard, int note) {
    return std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(note - ec::lowestNote)));
}

/// The strings of partial `number` of `note`'s key, tuned to `pitch`, worked out directly: each
/// string's displacement x_i (as a complex amplitude) obeys x_i' = d_i x_i - b sum x_j, d_i its
/// own -loss + i omega and b the bridge's share. Every string starts at 1 (a strike moves them
/// alike); returns their average at each of `times`, in seconds, by fourth-order Runge-Kutta in
/// small steps, turning with the strings' average frequency so the steps stay small beside what
/// changes.
std::vector<Complex> coupledStrings(const models::StringConfig& config, int note, double pitch,
                                    int number, std::span<const double> times) {
    const std::size_t strings = models::stringCount(config, note);
    const double detune = ec::curveAt(config.unisonDetune, note);
    const double length = ec::curveAt(config.length, note) / 1000.0;
    const double bridge = models::tension(config, note, pitch) / (length * models::bridgeImpedance);
    const double b = models::inharmonicity(config, note, pitch);
    // Each string's own loss, as the key's (the strings are a cent or two apart, which moves it by
    // well under a thousandth).
    const double own = models::decayRate(config, note, pitch, number) - bridge;
    std::vector<Complex> d;
    for (std::size_t i = 0; i < strings; ++i) {
        const double f = pitch * std::exp2(models::stringOffset(strings, i, detune) / 1200.0) *
                         models::partialRatio(number, b);
        d.emplace_back(-own, 2.0 * std::numbers::pi * f);
    }
    Complex centre{};
    for (const Complex di : d) {
        centre += di;
    }
    centre /= static_cast<double>(strings);
    const auto slope = [&](const std::vector<Complex>& x) {
        Complex sum{};
        for (const Complex xi : x) {
            sum += xi;
        }
        std::vector<Complex> dx(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            dx[i] = ((d[i] - centre) * x[i]) - (bridge * sum);
        }
        return dx;
    };
    const auto plus = [](std::vector<Complex> x, const std::vector<Complex>& dx, double h) {
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] += h * dx[i];
        }
        return x;
    };
    constexpr double step = 1e-4;
    std::vector<Complex> x(strings, Complex{1.0, 0.0});
    double t = 0.0;
    std::vector<Complex> result;
    for (const double until : times) {
        while (t < until - (step / 2.0)) {
            const auto k1 = slope(x);
            const auto k2 = slope(plus(x, k1, step / 2.0));
            const auto k3 = slope(plus(x, k2, step / 2.0));
            const auto k4 = slope(plus(x, k3, step));
            for (std::size_t i = 0; i < strings; ++i) {
                x[i] += step / 6.0 * (k1[i] + (2.0 * k2[i]) + (2.0 * k3[i]) + k4[i]);
            }
            t += step;
        }
        Complex mean{};
        for (const Complex xi : x) {
            mean += xi;
        }
        result.push_back(std::exp(centre * t) * mean / static_cast<double>(strings));
    }
    return result;
}

/// The strings' average at `t` seconds after a push of 1, from the unison's modes.
Complex fromModes(const models::Unison& unison, double t) {
    Complex sum{};
    for (std::size_t e = 0; e < unison.count; ++e) {
        const models::UnisonMode& mode = unison.modes.at(e);
        const Complex lambda{-mode.decayRate, 2.0 * std::numbers::pi * mode.frequency};
        sum += Complex{mode.shareRe, mode.shareIm} * std::exp(lambda * t);
    }
    return sum;
}

/// The shares of `unison`'s modes, added up.
Complex shares(const models::Unison& unison) {
    Complex sum{};
    for (std::size_t e = 0; e < unison.count; ++e) {
        sum += Complex{unison.modes.at(e).shareRe, unison.modes.at(e).shareIm};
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
    auto out = ec::renderOffline(keyboard, events, seconds(s));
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
    for (const double detune : {1.0, 8.0}) {
        models::StringConfig config;
        config.unisonDetune = {{ec::lowestNote, detune}};
        for (const int note : {a1, c4, a4, 100}) {
            const double pitch = ec::equalTemperament(note, 440.0);
            for (const int number : {1, 2, 5, 12}) {
                INFO("detune " << detune << ", note " << note << ", partial " << number);
                const models::Unison unison = models::unison(config, note, pitch, number);
                CHECK(unison.count == models::stringCount(config, note));
                CHECK_THAT(shares(unison).real(), WithinAbs(1.0, 1e-9));
                CHECK_THAT(shares(unison).imag(), WithinAbs(0.0, 1e-9));
                const std::array times{0.05, 0.3, 1.0, 2.5};
                const auto exact = coupledStrings(config, note, pitch, number, times);
                for (std::size_t i = 0; i < times.size(); ++i) {
                    INFO("at " << times.at(i) << " s");
                    CHECK(std::abs(fromModes(unison, times.at(i)) - exact[i]) < 1e-3);
                }
            }
        }
    }
}

TEST_CASE("strings moving together lose to the bridge once for each string") {
    // Tuned alike, a key's strings only ever move together, as one mode losing the bridge's share
    // k times over (Weinreich 1977): a single string's own decay, and the bridge's share k - 1
    // times more.
    models::StringConfig config;
    config.unisonDetune = {{ec::lowestNote, 0.01}};
    const double pitch = 440.0;
    const double length = ec::curveAt(config.length, a4) / 1000.0;
    const double bridge = models::tension(config, a4, pitch) / (length * models::bridgeImpedance);
    const models::Unison unison = models::unison(config, a4, pitch, 1);
    CHECK_THAT(unison.sharedDecayRate,
               WithinRel(models::decayRate(config, a4, pitch, 1) + (2.0 * bridge), 1e-4));
    // Struck, they barely drift apart in a second: the strings' average falls at that pace.
    const double t = 1.0;
    CHECK_THAT(std::abs(fromModes(unison, t)),
               WithinRel(std::exp(-unison.sharedDecayRate * t), 0.01));
}

TEST_CASE("near an exceptional point, the unison's modes stay renderable and right") {
    // A1's two strings, tuned apart by about what the bridge takes from each, have two modes that
    // nearly coincide and nearly cancel. Swept finely across that point, no share grows past 8 and
    // the modes still give the strings' motion, within what moving the detune a little changes.
    models::StringConfig config;
    const double pitch = ec::equalTemperament(a1, 440.0);
    const double length = ec::curveAt(config.length, a1) / 1000.0;
    const double bridge = models::tension(config, a1, pitch) / (length * models::bridgeImpedance);
    // The strings' frequencies half the bridge's share apart each way of their average.
    const double exceptional =
        1200.0 * std::log2(1.0 + (2.0 * bridge / (2.0 * std::numbers::pi * pitch)));
    for (int j = -20; j <= 20; ++j) {
        const double detune = exceptional * (1.0 + (j * 2e-4));
        config.unisonDetune = {{ec::lowestNote, detune}};
        INFO("detune " << detune << " cents");
        const models::Unison unison = models::unison(config, a1, pitch, 1);
        double largest = 0.0;
        for (std::size_t e = 0; e < unison.count; ++e) {
            largest = std::max(largest,
                               std::hypot(unison.modes.at(e).shareRe, unison.modes.at(e).shareIm));
        }
        CHECK(largest <= 8.0);
        CHECK_THAT(shares(unison).real(), WithinAbs(1.0, 1e-9));
        const std::array times{0.3, 1.0, 3.0};
        const auto exact = coupledStrings(config, a1, pitch, 1, times);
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
    // A trichord's strings sit at -d, 0 and +d; a bichord's at -d/2 and +d/2.
    CHECK(models::stringOffset(3, 0, 1.5) == -1.5);
    CHECK(models::stringOffset(3, 1, 1.5) == 0.0);
    CHECK(models::stringOffset(3, 2, 1.5) == 1.5);
    CHECK(models::stringOffset(2, 0, 1.5) == -0.75);
    CHECK(models::stringOffset(2, 1, 1.5) == 0.75);
    CHECK(models::stringOffset(1, 0, 1.5) == 0.0);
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
    // C4's three strings, a cent apart: the strings start together and push hard on the bridge,
    // then drift apart and ring on. Moving together they lose what each loses itself and three
    // times the bridge's share, so the first fall is near that.
    const auto three = envelope(held(sineUnisons(1.0), c4, 6.0), window);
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
    const auto perfect = envelope(held(sineUnisons(0.01), a4, 4.0), window);
    const auto tuned = envelope(held(sineUnisons(1.0), a4, 4.0), window);
    const auto honkyTonk = envelope(held(sineUnisons(8.0), a4, 4.0), window);
    // Perfectly in tune, the strings never drift apart: the envelope only falls.
    for (std::size_t i = 10; i < perfect.size(); ++i) {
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
        return ec::renderOffline(keyboard, events, seconds(0.5));
    };
    CHECK(render(256) == render(37));
}

TEST_CASE("a ringing unison takes a new number of strings without a click") {
    auto keyboard = models::testing::makeTestKeyboard(sineUnisons(1.0));
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    auto out = ec::renderOffline(keyboard, events, seconds(0.3));
    const float before = out.back();
    models::PianoConfig one = sineUnisons(1.0);
    one.string.strings = {{ec::lowestNote, 1.0}};
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(one));
    CHECK(stringKey(keyboard, a4).coeffs.strings == 1);
    const auto after = ec::renderOffline(keyboard, {}, seconds(0.2));
    // The sound carries on from where it was: a smooth sine moves by at most 2 pi f / SR times
    // its size from one sample to the next.
    const double limit = 2.0 * std::numbers::pi * 440.0 / sampleRate * models::StringConfig{}.gain;
    CHECK(std::abs(after.front() - before) < 2.0 * limit);
    float steepest = 0.0F;
    for (std::size_t i = 1; i < after.size(); ++i) {
        steepest = std::max(steepest, std::abs(after[i] - after[i - 1]));
    }
    CHECK(steepest < 2.0 * limit);
    CHECK(keyboard.diagnostics.total == 0);
}
