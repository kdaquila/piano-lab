// The stretch (step 5.3): a loud string's pitch glide, its phantom partials and its longitudinal
// modes. How a render sounds is checked by the sound-quality tests too (analysis/tests).

#include "harness.hpp"

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <variant>
#include <vector>

namespace models = pianolab::models;
namespace ec = pianolab::engine_core;
using Catch::Matchers::WithinRel;
using models::testing::sampleRate;

namespace {

constexpr int e1 = 28;
constexpr int g1 = 31;
constexpr int g2 = 43;
constexpr int a2 = 45;
constexpr int c4 = 60;

std::size_t seconds(double s) {
    return static_cast<std::size_t>(std::lround(s * sampleRate));
}

const models::StringKey& stringKey(const models::StringKeyboard& keyboard, int note) {
    return std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(note - ec::lowestNote)));
}

/// `key` struck at `velocity` and held for `length` samples, rendered a chunk at a time; without
/// its longitudinal modes if `longitudinal` is false.
std::vector<float> play(models::StringKey key, float velocity, std::size_t length,
                        bool longitudinal = true) {
    key = models::strike(key, velocity);
    if (!longitudinal) {
        key.state.longitudinal.count = 0;
    }
    std::vector<float> out(length);
    for (std::size_t at = 0; at < length; at += models::chunkSize) {
        key = models::renderAdd(key, models::testing::atBridge(std::span(out).subspan(
                                         at, std::min(models::chunkSize, length - at))));
    }
    return out;
}

/// The string's stretch, as a pitch: how many cents a stretch `s` raises its fundamental by.
double cents(double s) {
    return 1200.0 * std::log2(1.0 + (s / 2.0));
}

/// The frequency of a sine, from its rising zero crossings.
double measureFrequency(std::span<const float> samples) {
    std::vector<double> crossings;
    for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
        const double a = samples[i];
        const double b = samples[i + 1];
        if (a < 0.0 && b >= 0.0) {
            crossings.push_back(static_cast<double>(i) + a / (a - b));
        }
    }
    REQUIRE(crossings.size() >= 2);
    const auto periods = static_cast<double>(crossings.size() - 1);
    return periods * sampleRate / (crossings.back() - crossings.front());
}

/// The size of `samples`' component at `frequency` hertz, under a Hann window.
double level(std::span<const float> samples, double frequency) {
    using std::numbers::pi;
    double re = 0.0;
    double im = 0.0;
    const auto count = static_cast<double>(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto t = static_cast<double>(i);
        const double window = 0.5 - (0.5 * std::cos(2.0 * pi * t / count));
        const double angle = 2.0 * pi * frequency * t / sampleRate;
        re += window * samples[i] * std::cos(angle);
        im += window * samples[i] * std::sin(angle);
    }
    return std::hypot(re, im) / count;
}

/// The loudest a component near `frequency` gets, within `width` hertz either side.
double peakNear(std::span<const float> samples, double frequency, double width) {
    double best = 0.0;
    const auto steps = static_cast<int>(std::floor(2.0 * width / 0.25));
    for (int step = 0; step <= steps; ++step) {
        best = std::max(best, level(samples, frequency - width + (0.25 * step)));
    }
    return best;
}

/// The frequency, in hertz, a mode turning by `cos` + i `sin` a sample sounds at.
double turnFrequency(float cos, float sin) {
    return std::atan2(static_cast<double>(sin), static_cast<double>(cos)) * sampleRate /
           (2.0 * std::numbers::pi);
}

double rms(std::span<const float> samples) {
    double sum = 0.0;
    for (const float sample : samples) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

/// A string's core stretching stiffness E S, in newtons, from `config`.
double stretchingStiffness(const models::StringConfig& config, int note) {
    const double core = ec::curveAt(config.coreDiameter, note) / 1000.0;
    return ec::curveAt(config.youngsModulus, note) * 1e9 * std::numbers::pi * core * core / 4.0;
}

} // namespace

TEST_CASE("the stretch comes from the string's design") {
    // E S pi^2 / (8 L^2 T), from the core's stiffness and the length and tension it's tuned at:
    // the pitch its strings are tuned to so that, on the board, the key sounds where it does.
    const models::PianoConfig config = models::testing::testConfig();
    const auto keyboard = models::testing::makeTestKeyboard(config);
    const auto bridges = pianolab::testing::builtInBridges(config.string);
    for (const int note : {ec::lowestNote, c4, ec::highestNote}) {
        const models::ModeCoeffs& fundamental = stringKey(keyboard, note).coeffs.modes[0];
        const double pitch = models::tunedOnBoard(
            config.string, note, turnFrequency(fundamental.cosStep, fundamental.sinStep),
            bridges.at(static_cast<std::size_t>(note - ec::lowestNote)));
        const double length = ec::curveAt(config.string.length, note) / 1000.0;
        const double expected =
            stretchingStiffness(config.string, note) * std::numbers::pi * std::numbers::pi /
            (8.0 * length * length * models::tension(config.string, note, pitch));
        INFO("note " << note);
        CHECK_THAT(stringKey(keyboard, note).coeffs.stretchPerSquare, WithinRel(expected, 1e-6));
    }
}

TEST_CASE("a fortissimo starts sharp and settles as it fades; a pianissimo doesn't glide") {
    // G2 as a sine (one partial), so its pitch is a zero-crossing count: struck hard it swings
    // far enough to stretch, and sounds sharp until it fades; struck softly it doesn't. (One of
    // the keys whose string rings for long on the built-in board.)
    models::PianoConfig config = models::testing::testConfig();
    config.string.detail = 1;
    const auto keyboard = models::testing::makeTestKeyboard(config);
    const auto glide = [&](float velocity) {
        const auto out = play(stringKey(keyboard, g2), velocity, seconds(4.0));
        const double early = measureFrequency(std::span(out).subspan(seconds(0.02), seconds(0.2)));
        const double late = measureFrequency(std::span(out).subspan(seconds(3.5), seconds(0.5)));
        return 1200.0 * std::log2(early / late);
    };
    const double loud = glide(1.0F);
    const double soft = glide(0.25F);
    INFO("fortissimo glides " << loud << " cents, pianissimo " << soft);
    CHECK(loud > 0.5);
    CHECK(loud < 20.0);
    CHECK(std::abs(soft) < 0.02);
}

TEST_CASE("a loud note's stretch is a few cents at most across the keyboard") {
    // With every partial, the hardest strike stretches each string by a few thousandths: a few
    // cents at first, settling as it fades (middle C's is about 5: its high partials, which lose
    // little to their steel's heat (step 7.3), keep stretching it). A mezzo-forte stretches it far
    // less.
    const auto keyboard = models::testing::makeTestKeyboard(models::testing::unisonConfig());
    for (const int note : {ec::lowestNote, e1, c4, 84}) {
        INFO("note " << note);
        models::StringKey key = models::strike(stringKey(keyboard, note), 1.0F);
        std::vector<float> out(seconds(2.0));
        key =
            models::renderAdd(key, models::testing::atBridge(std::span(out).first(seconds(0.05))));
        const double early = cents(key.state.stretch);
        key = models::renderAdd(key,
                                models::testing::atBridge(std::span(out).subspan(seconds(0.05))));
        const double late = cents(key.state.stretch);
        INFO("early " << early << " cents, late " << late);
        CHECK(early > 0.5);
        CHECK(early < 6.0);
        CHECK(late < early / 2.0);

        models::StringKey softly = models::strike(stringKey(keyboard, note), 0.5F);
        softly = models::renderAdd(softly,
                                   models::testing::atBridge(std::span(out).first(seconds(0.05))));
        CHECK(cents(softly.state.stretch) < early / 10.0);
    }
}

TEST_CASE("a bass string's longitudinal modes sit where its design puts them") {
    // Along its length a string rings at k / (2 L) sqrt(E S / mu): far above its pitch, more than
    // 10 times it (Conklin, JASA 105(1), 1999). Each is moved at most a quarter of the gap between
    // the partial sums driving it (about half the pitch, more high up, where the partials spread)
    // off a sum that sits right on it.
    const models::PianoConfig config = models::testing::testConfig();
    const auto keyboard = models::testing::makeTestKeyboard(config);
    for (const int note : {ec::lowestNote, e1, g1, c4}) {
        const double pitch = ec::equalTemperament(note, 440.0);
        const double length = ec::curveAt(config.string.length, note) / 1000.0;
        const double first = std::sqrt(stretchingStiffness(config.string, note) /
                                       models::linearDensity(config.string, note)) /
                             (2.0 * length);
        const models::StringKey& key = stringKey(keyboard, note);
        const models::Longitudinal& modes = key.coeffs.longitudinal;
        const auto partial = [&](std::size_t n) {
            const models::ModeCoeffs& mode = key.coeffs.modes.at(n - 1);
            return turnFrequency(mode.cosStep, mode.sinStep);
        };
        INFO("note " << note);
        REQUIRE(modes.count > 0);
        CHECK(first > 10.0 * pitch);
        for (std::size_t k = 1; k <= modes.count; ++k) {
            const models::LongModeCoeffs& mode = modes.modes.at(k - 1);
            const double f = turnFrequency(mode.poleRe, mode.poleIm);
            INFO("mode " << k);
            REQUIRE(mode.lastPair >= mode.firstPair);
            if (mode.lastPair == mode.firstPair) {
                // A single sum has no gap to sit in: the mode stays where its design puts it.
                CHECK_THAT(f, WithinRel(static_cast<double>(k) * first, 1e-5));
                continue;
            }
            // The widest gap between its drive's sums, at its top.
            const std::size_t top = mode.lastPair;
            const double gap =
                partial(top) + partial(top + k) - partial(top - 1) - partial(top + k - 1);
            CHECK(std::abs(f - (static_cast<double>(k) * first)) <= (gap / 4.0) + 1e-6);
        }
    }
    // As measured: a G1 string's first near 690 Hz (Bank, PhD thesis 2006, figure 5.2), an E1's
    // near 600 Hz (Podlesak and Lee, JASA 83(1), 1988, as Conklin cites them).
    const auto firstOf = [&](int note) {
        const models::LongModeCoeffs& mode = stringKey(keyboard, note).coeffs.longitudinal.modes[0];
        return turnFrequency(mode.poleRe, mode.poleIm);
    };
    CHECK_THAT(firstOf(g1), WithinRel(690.0, 0.05));
    CHECK_THAT(firstOf(e1), WithinRel(600.0, 0.1));
}

TEST_CASE("phantom partials appear at sums of partials and grow faster than the note") {
    // G1, one string, struck hard: what the longitudinal modes add peaks at the sums of
    // neighbouring partials f_n + f_(n+1), Conklin's odd phantoms from adjacent parents, near the
    // first longitudinal mode, and not between them. Struck softer, they fall faster than the
    // partials do: they come from the square of the motion.
    const auto keyboard = models::testing::makeTestKeyboard(models::testing::testConfig());
    const models::StringKey& key = stringKey(keyboard, g1);
    const auto partial = [&](std::size_t n) {
        const models::ModeCoeffs& mode = key.coeffs.modes.at(n - 1);
        return turnFrequency(mode.cosStep, mode.sinStep);
    };
    const models::LongModeCoeffs& first = key.coeffs.longitudinal.modes[0];
    REQUIRE(first.lastPair >= first.firstPair);
    const double resonance = turnFrequency(first.poleRe, first.poleIm);
    // The sum of neighbours nearest the first longitudinal mode.
    std::size_t parent = first.firstPair;
    for (std::size_t n = first.firstPair; n <= first.lastPair; ++n) {
        if (std::abs(partial(n) + partial(n + 1) - resonance) <
            std::abs(partial(parent) + partial(parent + 1) - resonance)) {
            parent = n;
        }
    }
    const double phantom = partial(parent) + partial(parent + 1);
    const double next = partial(parent + 1) + partial(parent + 2);
    struct Levels {
        double phantom;
        double between;
        double note;
    };
    // From 0.3 s, after the longitudinal modes' own ringing has died away.
    const auto measure = [&](float velocity) {
        const auto with = play(key, velocity, seconds(1.3));
        const auto without = play(key, velocity, seconds(1.3), false);
        std::vector<float> added(with.size());
        for (std::size_t i = 0; i < with.size(); ++i) {
            added[i] = with[i] - without[i];
        }
        const auto window = std::span<const float>(added).subspan(seconds(0.3));
        return Levels{.phantom = peakNear(window, phantom, 1.0),
                      .between = level(window, (phantom + next) / 2.0),
                      .note = rms(std::span<const float>(without).subspan(seconds(0.3)))};
    };
    const Levels loud = measure(1.0F);
    const Levels softer = measure(0.6F);
    INFO("phantom at " << phantom << " Hz, " << loud.phantom / loud.between
                       << " times what's between");
    CHECK(loud.phantom > 30.0 * loud.between);
    // From the softer strike to the loud one the note grows by some factor; the phantom by about
    // its square, less a little for the glide's few cents moving it.
    const double noteGrows = loud.note / softer.note;
    const double phantomGrows = loud.phantom / softer.phantom;
    INFO("the note grows " << noteGrows << " times, the phantom " << phantomGrows);
    CHECK(noteGrows > 1.5);
    CHECK(phantomGrows > 0.8 * noteGrows * noteGrows);
}

TEST_CASE("soft playing doesn't stretch the strings audibly") {
    // A piano (velocity 0.25) across the keyboard: the longitudinal modes add nothing within
    // 34 dB of the note, and the glide is a twentieth of a cent at most, a hundred times less
    // than anyone hears. (The hammers fitted in 7.5 strike the lowest bass harder softly, its
    // felt flatter and so firmer at a small squash: A0 adds about 38 dB down, where it was 42.)
    const auto keyboard = models::testing::makeTestKeyboard(models::testing::unisonConfig());
    for (const int note : {ec::lowestNote, e1, g1, a2, c4, 69, 84, ec::highestNote}) {
        INFO("note " << note);
        const auto with = play(stringKey(keyboard, note), 0.25F, seconds(1.0));
        const auto without = play(stringKey(keyboard, note), 0.25F, seconds(1.0), false);
        std::vector<float> added(with.size());
        for (std::size_t i = 0; i < with.size(); ++i) {
            added[i] = with[i] - without[i];
        }
        CHECK(rms(added) < 0.02 * rms(without));
        models::StringKey key = models::strike(stringKey(keyboard, note), 0.25F);
        std::vector<float> out(seconds(0.05));
        key = models::renderAdd(key, models::testing::atBridge(out));
        CHECK(cents(key.state.stretch) < 0.05);
    }
}

TEST_CASE("the longitudinal modes stop being driven once they fade beyond hearing") {
    // C4 struck hard: driven while the hammer's on it and while its longitudinal sound is heard,
    // then not, until it's struck again.
    const auto keyboard = models::testing::makeTestKeyboard(models::testing::unisonConfig());
    models::StringKey key = models::strike(stringKey(keyboard, c4), 1.0F);
    std::vector<float> out(seconds(1.0));
    key =
        models::renderAdd(key, models::testing::atBridge(std::span(out).first(models::chunkSize)));
    CHECK(key.state.stretching);
    key = models::renderAdd(key,
                            models::testing::atBridge(std::span(out).subspan(models::chunkSize)));
    CHECK_FALSE(key.state.stretching);
    CHECK_FALSE(models::isSilent(key));
    key = models::strike(key, 1.0F);
    key =
        models::renderAdd(key, models::testing::atBridge(std::span(out).first(models::chunkSize)));
    CHECK(key.state.stretching);
}

TEST_CASE("a stretching string's sound doesn't depend on how it's cut into blocks") {
    // A0 struck hard, its longitudinal modes driven throughout: rendered in blocks of odd sizes,
    // it matches a render in whole chunks sample for sample.
    const auto keyboard = models::testing::makeTestKeyboard(models::testing::unisonConfig());
    const auto whole = play(stringKey(keyboard, ec::lowestNote), 1.0F, seconds(0.5));
    models::StringKey key = models::strike(stringKey(keyboard, ec::lowestNote), 1.0F);
    std::vector<float> cut(whole.size());
    std::size_t at = 0;
    for (std::size_t block = 1; at < cut.size(); block = (block * 7 % 101) + 1) {
        const std::size_t length = std::min(block, cut.size() - at);
        key = models::renderAdd(key, models::testing::atBridge(std::span(cut).subspan(at, length)));
        at += length;
    }
    CHECK(cut == whole);
}
