// Tests for the hammer (step 2.1): where it strikes, how long it stays on the string, and how
// strongly that starts each partial. How the partials sound is measured by the sound-quality
// tests in analysis/tests/test_sound.py.

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/piano_key.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

} // namespace

TEST_CASE("hammer settings are spread along the keyboard on a log scale") {
    CHECK_THAT(models::alongKeyboard(2.0, 8.0, ec::lowestNote), WithinRel(2.0, 1e-12));
    CHECK_THAT(models::alongKeyboard(2.0, 8.0, ec::highestNote), WithinRel(8.0, 1e-12));
    // Halfway along the 87 semitones: the geometric mean.
    const double halfway = (ec::lowestNote + ec::highestNote) / 2.0;
    CHECK(models::alongKeyboard(2.0, 8.0, static_cast<int>(std::floor(halfway))) < 4.0);
    CHECK(models::alongKeyboard(2.0, 8.0, static_cast<int>(std::ceil(halfway))) > 4.0);

    const models::HammerConfig config;
    CHECK(models::strikePosition(config, ec::lowestNote) == config.strikePositionLow);
    CHECK_THAT(models::strikePosition(config, ec::highestNote),
               WithinRel(config.strikePositionHigh, 1e-12));
}

TEST_CASE("the built-in hammers stay on the string 4 ms in the bass and 0.7 ms in the treble") {
    const models::HammerConfig config;
    CHECK_THAT(models::contactTime(config, ec::lowestNote), WithinRel(0.004, 0.01));
    CHECK_THAT(models::contactTime(config, ec::highestNote), WithinRel(0.0007, 0.01));
    // Heavier is longer, stiffer is shorter: pi sqrt(m / K).
    models::HammerConfig heavier = config;
    heavier.massLow *= 4.0;
    CHECK_THAT(models::contactTime(heavier, ec::lowestNote),
               WithinRel(2.0 * models::contactTime(config, ec::lowestNote), 1e-12));
    models::HammerConfig stiffer = config;
    stiffer.stiffnessLow *= 4.0;
    CHECK_THAT(models::contactTime(stiffer, ec::lowestNote),
               WithinRel(0.5 * models::contactTime(config, ec::lowestNote), 1e-12));
}

TEST_CASE("a strike can't sound the partials with a node where it lands") {
    // Struck at 1/8 of the length: partials 8 and 16 have a node there.
    CHECK_THAT(models::partialStrength(0.125, 0.0, 8, 800.0), WithinAbs(0.0, 1e-12));
    CHECK_THAT(models::partialStrength(0.125, 0.0, 16, 1600.0), WithinAbs(0.0, 1e-12));
    // Struck in the middle: no even partials.
    CHECK_THAT(models::partialStrength(0.5, 0.0, 2, 200.0), WithinAbs(0.0, 1e-12));
    CHECK_THAT(models::partialStrength(0.5, 0.0, 1, 100.0), WithinAbs(1.0, 1e-12));
}

TEST_CASE("the felt's contact rolls the partials off at 12 dB an octave") {
    const double contact = 0.002; // corner at 1 / (2 x contact) = 250 Hz
    const double position = 0.5;  // the fundamental at full shape, sin(pi / 2) = 1
    // At the corner, half strength (-6 dB).
    CHECK_THAT(models::partialStrength(position, contact, 1, 250.0), WithinRel(0.5, 1e-12));
    // Far above it, a quarter each octave (-12 dB).
    const double at4k = models::partialStrength(position, contact, 1, 4'000.0);
    const double at8k = models::partialStrength(position, contact, 1, 8'000.0);
    CHECK_THAT(at8k / at4k, WithinRel(0.25, 0.01));
}

TEST_CASE("hammer settings are checked and named") {
    models::PianoConfig config;
    config.hammer.massLow = 0.0;
    config.hammer.strikePositionHigh = 0.9;
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 2);
    CHECK(
        result.errors[0].message.starts_with("hammer.strikePositionHigh: 0.9 is outside 0.02-0.5"));
    CHECK(result.errors[1].message.starts_with("hammer.massLow: 0 g is outside 1-50 g"));
    CHECK(result.config->hammer.massLow == models::HammerConfig{}.massLow);
}
