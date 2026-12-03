// Tests for the hammer (step 4.4): its settings, its speed, and the strike the string works out
// against it, live. How the strike sounds (louder and brighter as the hammer speeds up) is measured
// by the sound-quality tests in analysis/tests/test_sound.py.

#include "harness.hpp"

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

/// MIDI `note`'s string, built from `config` at `sampleRate`.
models::StringKey stringFor(int note, const models::PianoConfig& config, double sampleRate) {
    models::PianoConfig rated = config;
    rated.render.sampleRate = sampleRate;
    const auto valid = models::validate(rated);
    REQUIRE(valid.errors.empty());
    const auto pitches = models::stretchTuning(valid.config->tuning, valid.config->string);
    return models::makeStringKey(note, pitches.at(static_cast<std::size_t>(note - ec::lowestNote)),
                                 ec::validPart(valid.config, &models::PianoConfig::string),
                                 ec::validPart(valid.config, &models::PianoConfig::hammer),
                                 sampleRate);
}

/// `key` struck at `velocity`, rendered until its hammer has left the string.
models::StringKey struck(models::StringKey key, float velocity) {
    key = models::strike(key, velocity);
    std::array<float, models::chunkSize> block{};
    while (key.state.hammer.flying) {
        key = models::renderAdd(key, block);
    }
    return key;
}

/// How long `velocity`'s hammer stays on MIDI `note`'s string, in seconds.
double contact(int note, float velocity) {
    const auto key = struck(stringFor(note, models::testing::testConfig(), 48'000.0), velocity);
    return static_cast<double>(key.state.hammer.samples) / 48'000.0;
}

/// The energy of `key`'s string, in joules, from its modes: each a mass mu L / 2 swinging at its
/// frequency.
double stringEnergy(const models::StringKey& key, double mu, double length, double sampleRate) {
    double energy = 0.0;
    for (std::size_t n = 0; n < key.coeffs.modeCount; ++n) {
        const auto& turn = key.coeffs.modes.at(n);
        const double omega = std::atan2(turn.sinStep, turn.cosStep) * sampleRate;
        const auto& mode = key.state.modes.at(n);
        const double size = std::hypot(mode.cos, mode.sin);
        energy += 0.25 * mu * length * omega * omega * size * size;
    }
    return energy;
}

} // namespace

TEST_CASE("the strike position follows its curve along the keyboard") {
    models::HammerConfig config;
    CHECK(models::strikePosition(config, ec::lowestNote) == 0.125);
    CHECK(models::strikePosition(config, ec::highestNote) == 0.0625);
    config.strikePosition = ec::Curve{{40, 0.2}, {60, 0.1}};
    CHECK(models::strikePosition(config, ec::lowestNote) == 0.2);
    CHECK_THAT(models::strikePosition(config, 50), WithinRel(std::sqrt(0.2 * 0.1), 1e-12));
    CHECK(models::strikePosition(config, ec::highestNote) == 0.1);
}

TEST_CASE("the built-in hammers are Chaigne and Askenfelt's C2, C4 and C7") {
    const models::HammerConfig config;
    const auto c2 = models::hammerFor(config, 36);
    CHECK_THAT(c2.mass, WithinRel(0.0049, 1e-12));
    CHECK_THAT(c2.stiffness, WithinRel(4e8, 1e-12));
    CHECK_THAT(c2.exponent, WithinRel(2.3, 1e-12));
    const auto c4 = models::hammerFor(config, 60);
    CHECK_THAT(c4.mass, WithinRel(0.00297, 1e-12));
    CHECK_THAT(c4.stiffness, WithinRel(4.5e9, 1e-12));
    CHECK_THAT(c4.exponent, WithinRel(2.5, 1e-12));
    const auto c7 = models::hammerFor(config, 96);
    CHECK_THAT(c7.mass, WithinRel(0.0022, 1e-12));
    CHECK_THAT(c7.stiffness, WithinRel(1e12, 1e-12));
    CHECK_THAT(c7.exponent, WithinRel(3.0, 1e-12));
    // Level beyond them.
    CHECK(models::hammerFor(config, ec::lowestNote).mass == c2.mass);
    CHECK(models::hammerFor(config, ec::highestNote).stiffness == c7.stiffness);
}

TEST_CASE("the hammer's speed is a straight line over the velocities") {
    CHECK(models::hammerSpeed(0.0F) == models::slowestHammer);
    CHECK(models::hammerSpeed(1.0F) == models::fastestHammer);
    CHECK_THAT(models::hammerSpeed(0.5F),
               WithinRel((models::slowestHammer + models::fastestHammer) / 2.0, 1e-12));
    CHECK(models::hammerSpeed(2.0F) == models::fastestHammer);
    CHECK(models::hammerSpeed(-1.0F) == models::slowestHammer);
}

TEST_CASE("a faster hammer leaves sooner, within the contacts measured on real pianos") {
    // A few milliseconds in the bass, well under one in the treble at its loudest (Askenfelt and
    // Jansson, "From touch to string vibrations", in "Five Lectures on the Acoustics of the
    // Piano", 1990).
    for (const int note : {36, 60, 96}) {
        INFO("note " << note);
        CHECK(contact(note, 1.0F) < contact(note, 0.5F));
        CHECK(contact(note, 0.5F) < contact(note, 0.1F));
    }
    CHECK(contact(36, 1.0F) > 0.002);
    CHECK(contact(36, 1.0F) < 0.005);
    CHECK(contact(96, 1.0F) < 0.001);
}

TEST_CASE("a strike can't sound the partials with a node where it lands") {
    models::PianoConfig config = models::testing::testConfig();
    config.hammer.strikePosition = ec::Curve{{ec::lowestNote, 0.125}};
    const auto key = struck(stringFor(45, config, 48'000.0), 1.0F);
    // Partials 8 and 16 have a node at 1/8: the hammer can't push them.
    CHECK_THAT(key.coeffs.strikeModes.at(7).push, WithinAbs(0.0, 1e-15));
    CHECK(std::hypot(key.state.modes.at(7).cos, key.state.modes.at(7).sin) == 0.0F);
    CHECK(std::hypot(key.state.modes.at(15).cos, key.state.modes.at(15).sin) == 0.0F);
    CHECK(std::hypot(key.state.modes.at(6).cos, key.state.modes.at(6).sin) > 0.0F);
}

TEST_CASE("the strike gives the string no more energy than the hammer brought, at any rate") {
    // Updated a step at a time, a stiff contact would feed itself energy and blow up: the
    // substeps keep it stable, from the lowest sample rate to the highest, at the fastest hammer.
    const models::PianoConfig config = models::testing::testConfig();
    for (const double rate : {8'000.0, 44'100.0, 96'000.0, 384'000.0}) {
        for (const int note : {ec::lowestNote, 36, 60, 84, 96, ec::highestNote}) {
            const auto before = stringFor(note, config, rate);
            if (before.coeffs.modeCount == 0) {
                continue;
            }
            const auto after = struck(before, 1.0F);
            const auto hammer = models::hammerFor(config.hammer, note);
            const double mu = models::linearDensity(config.string, note);
            const double length = ec::curveAt(config.string.length, note) / 1000.0;
            const double brought =
                0.5 * hammer.mass * models::fastestHammer * models::fastestHammer;
            const double left =
                0.5 * hammer.mass * after.state.hammer.speed * after.state.hammer.speed;
            INFO("rate " << rate << ", note " << note);
            CHECK(stringEnergy(after, mu, length, rate) + left <= brought * 1.01);
            // And up to C7 it took a good part of it: the strike really happened. C8 is struck
            // 3 mm from its end, where the string is so stiff the hammer bounces off almost as
            // fast as it came, leaving it about a hundredth.
            if (note <= 96) {
                CHECK(stringEnergy(after, mu, length, rate) > brought * 0.05);
            }
        }
    }
}

TEST_CASE("hammer settings are checked and named") {
    models::PianoConfig config;
    config.hammer.mass = ec::Curve{{ec::lowestNote, 0.0}};
    config.hammer.strikePosition = ec::Curve{{ec::lowestNote, 0.1}, {ec::highestNote, 0.9}};
    config.hammer.feltExponent = ec::Curve{{ec::lowestNote, 6.0}};
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 3);
    CHECK(result.errors[0].message.starts_with(
        "hammer.strikePosition: point 2's value 0.9 is outside 0.02-0.5"));
    CHECK(result.errors[1].message.starts_with(
        "hammer.mass: point 1's value 0 g is outside 0.5-50 g"));
    CHECK(result.errors[2].message.starts_with(
        "hammer.feltExponent: point 1's value 6 is outside 1-5"));
    CHECK(result.config->hammer.mass == models::HammerConfig{}.mass);
}
