// Engine-correctness tests for stretch tuning (step 3.2): the octave model, the curve it gives
// along the keyboard, and its settings. How the tuned piano sounds (its octaves' partials lining
// up) is measured by the sound-quality tests in analysis/tests/test_sound.py.

#include "harness.hpp"

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <variant>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

constexpr int a3 = 57;
constexpr int a4 = 69;

std::size_t index(int note) {
    return static_cast<std::size_t>(note - ec::lowestNote);
}

/// How many cents `hz` is from MIDI `note` in equal temperament at A4 = `a4Hz`.
double cents(double hz, int note, double a4Hz = 440.0) {
    return 1200.0 * std::log2(hz / ec::equalTemperament(note, a4Hz));
}

/// The cents from equal temperament of every key, tuned with the built-in settings.
std::array<double, ec::keyCount> builtInCurve() {
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, models::StringConfig{});
    std::array<double, ec::keyCount> result{};
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        result.at(index(note)) = cents(pitches.at(index(note)), note);
    }
    return result;
}

} // namespace

TEST_CASE("the octave type is wide in the bass and 2:1 at the top") {
    const ec::TuningConfig tuning;
    // Rigaud et al.'s typical tuning: kappa 3.5, so rho nears 4.5 in the low bass.
    CHECK_THAT(models::octaveType(tuning, ec::lowestNote), WithinRel(4.45, 0.01));
    CHECK_THAT(models::octaveType(tuning, 60), WithinRel(2.75, 1e-9)); // halfway at middle C
    CHECK_THAT(models::octaveType(tuning, 96), WithinRel(1.07, 0.01));
    for (int note = ec::lowestNote; note < 96; ++note) {
        CHECK(models::octaveType(tuning, note + 1) < models::octaveType(tuning, note));
    }
    ec::TuningConfig narrow;
    narrow.bassOctave = 1.0;
    CHECK(models::octaveType(narrow, ec::lowestNote) == 1.0); // 2:1 everywhere
}

TEST_CASE("A4 stays at the tuning pitch") {
    for (const double a4Hz : {440.0, 432.0}) {
        ec::TuningConfig tuning;
        tuning.a4Hz = a4Hz;
        const auto pitches = models::stretchTuning(tuning, models::StringConfig{});
        CHECK_THAT(pitches.at(index(a4)), WithinRel(a4Hz, 1e-12));
    }
}

TEST_CASE("each octave lines up the partials its octave type chooses") {
    // Partial 2 rho of the lower note on partial rho of the upper, with the stiff-string law.
    const ec::TuningConfig tuning;
    const models::StringConfig string;
    const auto pitches = models::stretchTuning(tuning, string);
    const auto partial = [&](int note, double number) {
        const double b = models::inharmonicity(string, note, pitches.at(index(note)));
        return pitches.at(index(note)) * number *
               std::sqrt((1.0 + (b * number * number)) / (1.0 + b));
    };
    // Every octave on the keyboard: A3-A4 sets the temperament octave, and every other is tuned
    // by an octave from it.
    for (int lower = ec::lowestNote; lower + 12 <= ec::highestNote; ++lower) {
        const double rho = models::octaveType(tuning, lower);
        INFO("octave from " << lower);
        CHECK_THAT(partial(lower, 2.0 * rho), WithinRel(partial(lower + 12, rho), 1e-9));
    }
}

TEST_CASE("the temperament octave is divided evenly") {
    const auto curve = builtInCurve();
    const double step = curve.at(index(a3)) / 12.0;
    for (int note = a3; note <= a4; ++note) {
        CHECK_THAT(curve.at(index(note)), WithinAbs(step * (a4 - note), 1e-9));
    }
}

TEST_CASE("the tuning follows the Railsback curve") {
    const auto curve = builtInCurve();
    // Within a few cents of equal temperament in the middle, flat in the bass, sharp in the
    // treble, within the range measured on real pianos (about -30 to +30 cents, more at C8). The
    // concert grand's bass strings are less stiff than step 3.1's fitted curve, so its bass
    // stretches less.
    CHECK(std::abs(curve.at(index(60))) < 3.0);
    CHECK_THAT(curve.at(index(ec::lowestNote)), WithinAbs(-8.7, 0.5));
    CHECK_THAT(curve.at(index(ec::highestNote)), WithinAbs(34.8, 0.5));
    CHECK(curve.at(index(ec::lowestNote)) > -35.0);
    // Rising octave by octave all the way up. Key by key it can dip a little where the strings'
    // stiffness does, at the bass break and the bottom keys, as measured tunings do.
    for (int note = ec::lowestNote; note + 12 <= ec::highestNote; ++note) {
        INFO("note " << note);
        CHECK(curve.at(index(note + 12)) > curve.at(index(note)));
    }
    for (int note = 48; note < ec::highestNote; ++note) {
        INFO("note " << note);
        CHECK(curve.at(index(note + 1)) > curve.at(index(note)));
    }
}

TEST_CASE("a stretch of 0 is strict equal temperament, and the stretch scales the curve") {
    // Scales it nearly in proportion: the strings' stiffness follows their tension, so a string
    // tuned further sharp is a little less stiff, and the other way round.
    ec::TuningConfig strict;
    strict.stretch = 0.0;
    ec::TuningConfig doubled;
    doubled.stretch = 2.0;
    const auto equal = models::stretchTuning(strict, models::StringConfig{});
    const auto twice = models::stretchTuning(doubled, models::StringConfig{});
    const auto curve = builtInCurve();
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        INFO("note " << note);
        CHECK_THAT(equal.at(index(note)), WithinRel(ec::equalTemperament(note, 440.0), 1e-12));
        CHECK_THAT(cents(twice.at(index(note)), note),
                   WithinAbs(2.0 * curve.at(index(note)), 0.03 * std::abs(curve.at(index(note)))));
    }
}

TEST_CASE("harmonic strings are tuned to strict equal temperament") {
    models::StringConfig harmonic;
    harmonic.inharmonicity = 0.0;
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, harmonic);
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        CHECK_THAT(pitches.at(index(note)), WithinRel(ec::equalTemperament(note, 440.0), 1e-12));
    }
}

TEST_CASE("the tuning follows the strings and the octave type") {
    const auto curve = builtInCurve();
    models::StringConfig stiffer;
    stiffer.inharmonicity = 2.0;
    const auto stiff = models::stretchTuning(ec::TuningConfig{}, stiffer);
    ec::TuningConfig narrow;
    narrow.bassOctave = 1.0;
    const auto twoToOne = models::stretchTuning(narrow, models::StringConfig{});
    for (const int note : {ec::lowestNote, 33, 96, ec::highestNote}) {
        INFO("note " << note);
        // Stiffer strings stretch further.
        CHECK(std::abs(cents(stiff.at(index(note)), note)) > std::abs(curve.at(index(note))));
        // Narrower octaves stretch less.
        CHECK(std::abs(cents(twoToOne.at(index(note)), note)) < std::abs(curve.at(index(note))));
    }
}

TEST_CASE("the keyboard plays the stretched pitches") {
    const auto keyboard = models::testing::makeTestKeyboard();
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, models::StringConfig{});
    for (const int note : {ec::lowestNote, a4, ec::highestNote}) {
        const auto& key = std::get<models::StringKey>(keyboard.keys.at(index(note)));
        const double step = std::atan2(key.coeffs.modes[0].sinStep, key.coeffs.modes[0].cosStep);
        CHECK_THAT(step * models::testing::sampleRate / (2.0 * std::numbers::pi),
                   WithinRel(pitches.at(index(note)), 1e-5));
    }
}

TEST_CASE("the tuning settings are checked") {
    models::PianoConfig config = models::testing::testConfig();
    config.tuning.stretch = 3.0;
    config.tuning.bassOctave = 0.5;
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 2);
    CHECK(result.errors[0].message.starts_with("tuning.stretch: 3 is outside 0-2"));
    CHECK(result.errors[1].message.starts_with("tuning.bassOctave: 0.5 is outside 1-8"));
}

TEST_CASE("strings far stiffer than a piano's widen no octave past a semitone") {
    // Short thick bars, at the largest B a design gives, four times over.
    models::StringConfig bars;
    bars.length = {{ec::lowestNote, 10.0}};
    bars.coreDiameter = {{ec::lowestNote, 10.0}};
    bars.youngsModulus = {{ec::lowestNote, 1000.0}};
    bars.inharmonicity = 4.0;
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, bars);
    for (int note = ec::lowestNote; note + 12 <= ec::highestNote; ++note) {
        INFO("note " << note);
        const double octave =
            1200.0 * std::log2(pitches.at(index(note + 12)) / pitches.at(index(note))) - 1200.0;
        CHECK(std::abs(octave) <= models::maxOctaveStretch + 1e-9);
    }
    // So A0 stays audible and C8 below 24 kHz.
    CHECK(pitches.at(index(ec::lowestNote)) > 20.0);
    CHECK(pitches.at(index(ec::highestNote)) < 6000.0);
    CHECK_THAT(pitches.at(index(a4)), WithinRel(440.0, 1e-12));
}
