// Tests for the hammer (step 4.4; its lossy felt, step 7.2): its settings, its speed, and the
// strike the string works out against it, live. How the strike sounds (louder and brighter as the
// hammer speeds up) is measured by the sound-quality tests in analysis/tests/test_sound.py.

#include "harness.hpp"

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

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
    // As the keyboard has it: stretch-tuned on the board, its strings tuned to sound there.
    const auto bridges = pianolab::testing::builtInBridges(valid.config->string);
    const auto key = static_cast<std::size_t>(note - ec::lowestNote);
    const auto pitches = models::stretchTuning(valid.config->tuning, valid.config->string, bridges);
    const double tuned =
        models::tunedOnBoard(valid.config->string, note, pitches.at(key), bridges.at(key));
    return models::makeStringKey(
        note, tuned, ec::validPart(valid.config, &models::PianoConfig::string),
        ec::validPart(valid.config, &models::PianoConfig::hammer),
        ec::validPart(valid.config, &models::PianoConfig::touch), sampleRate, bridges.at(key));
}

/// `key` struck at `velocity`, rendered until its hammer has left the string.
models::StringKey struck(models::StringKey key, float velocity) {
    key = models::strike(key, velocity);
    std::array<float, models::chunkSize> block{};
    while (key.state.hammer.flying) {
        key = models::renderAdd(key, models::testing::atBridge(block));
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
    CHECK(models::strikePosition(config, ec::lowestNote) == 0.1124);
    CHECK(models::strikePosition(config, ec::highestNote) == 0.06199);
    config.strikePosition = ec::Curve{{40, 0.2}, {60, 0.1}};
    CHECK(models::strikePosition(config, ec::lowestNote) == 0.2);
    CHECK_THAT(models::strikePosition(config, 50), WithinRel(std::sqrt(0.2 * 0.1), 1e-12));
    CHECK(models::strikePosition(config, ec::highestNote) == 0.1);
}

TEST_CASE("the built-in hammers are INRIA's Steinway D hammers, fitted within physical bounds") {
    // Chabassier and Durufle's formulas (INRIA RT-425) for key i from 1 (A0): mass 11.2 g - 0.062 g
    // a key; stiffness 10^(0.0531 i + 7.6425); the exponent a parabola; the loss R / K =
    // 10^(-0.04366 i - 2.294). Step 7.5 fitted them to the references within the bounds
    // `npm run fit` keeps (analysis/pianolab_analysis/fit.py): the mass within a factor of 1.4,
    // the stiffness within 4, the exponent within 0.5; the felt's loss is theirs.
    const models::HammerConfig config;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const double i = note - ec::lowestNote + 1;
        const auto hammer = models::hammerFor(config, note);
        INFO("note " << note);
        const double mass = (-6.2348e-5 * i) + 0.0112;
        CHECK(hammer.mass <= mass * 1.4 * 1.001);
        CHECK(hammer.mass >= mass / 1.4 / 1.001);
        const double stiffness = std::pow(10.0, (5.3097e-2 * i) + 7.6425);
        CHECK(hammer.stiffness <= stiffness * 4.0 * 1.001);
        CHECK(hammer.stiffness >= stiffness / 4.0 / 1.001);
        const double exponent = (2.4295e-4 * i * i) - (0.007703 * i) + 2.337;
        CHECK_THAT(hammer.exponent, WithinAbs(exponent, 0.501));
        CHECK_THAT(hammer.loss, WithinRel(std::pow(10.0, (-0.04366 * i) - 2.294), 0.01));
    }
}

TEST_CASE("the felt pushes harder going in than coming out: a hysteresis loop") {
    // Struck a sample at a time, its force against its squash to the power p: above the spring's
    // K x^p while it's squashed further, below it as it springs back. Without loss, on it.
    // (Sampled at the end of each sample, so the turn's own sample may land on either side.) Judged
    // where it's squashed to at least a thousandth of its deepest K x^p: as it lets go, any loss
    // at all, tau p v / x against the spring, grows without bound as x vanishes.
    for (const bool lossy : {true, false}) {
        models::PianoConfig config = models::testing::testConfig();
        if (!lossy) {
            config.hammer.feltLoss = ec::Curve{{ec::lowestNote, 1e-9}};
        }
        auto key = models::strike(stringFor(48, config, 48'000.0), 1.0F);
        const double stiffness = key.coeffs.hammer.stiffness;
        std::array<float, 1> sample{};
        struct Squash {
            double squashed;
            double force;
        };
        std::vector<Squash> loop;
        double deepest = 0.0;
        while (key.state.hammer.flying) {
            key = models::renderAdd(key, models::testing::atBridge(sample));
            loop.push_back(
                {.squashed = key.state.hammer.squashed, .force = key.state.hammer.force});
            deepest = std::max(deepest, key.state.hammer.squashed);
        }
        double before = 0.0;
        double above = 0.0;
        double below = 0.0;
        for (const auto& [squashed, force] : loop) {
            if (squashed >= 1e-3 * deepest && force > 0.0) {
                const double spring = stiffness * squashed;
                const double off = force - spring;
                if (squashed > before) {
                    above = std::max(above, off / spring);
                } else {
                    below = std::min(below, off / spring);
                }
            }
            before = squashed;
        }
        INFO("lossy " << lossy << ": up to " << above << " above, " << below << " below");
        if (lossy) {
            CHECK(above > 0.05);
            CHECK(below < -0.05);
        } else {
            CHECK(above < 1e-3);
            CHECK(below > -1e-3);
        }
    }
}

/// MIDI velocity `midi` as the engine has it.
float velocity(int midi) {
    return static_cast<float>(midi) / 127.0F;
}

TEST_CASE("velocity 1 throws the slowest hammer and 127 the fastest") {
    const models::TouchConfig touch{.slowestHammer = 0.3, .fastestHammer = 5.0, .weight = 0.4};
    CHECK_THAT(models::hammerSpeed(touch, velocity(1)), WithinRel(0.3, 1e-6));
    CHECK_THAT(models::hammerSpeed(touch, velocity(127)), WithinRel(5.0, 1e-6));
    // Outside the range, held to it.
    CHECK_THAT(models::hammerSpeed(touch, 0.0F), WithinRel(0.3, 1e-6));
    CHECK_THAT(models::hammerSpeed(touch, 2.0F), WithinRel(5.0, 1e-6));
    CHECK_THAT(models::hammerSpeed(touch, -1.0F), WithinRel(0.3, 1e-6));
}

TEST_CASE("the built-in touch is even in decibels") {
    // Each step of velocity multiplies the speed by the same ratio, so it adds the same number of
    // decibels: a note's peak is in proportion to its hammer's speed.
    const models::TouchConfig touch;
    const double step = std::pow(touch.fastestHammer / touch.slowestHammer, 1.0 / 126.0);
    for (int midi = 1; midi < 127; ++midi) {
        INFO("velocity " << midi);
        CHECK_THAT(models::hammerSpeed(touch, velocity(midi + 1)) /
                       models::hammerSpeed(touch, velocity(midi)),
                   WithinRel(step, 1e-5));
    }
}

TEST_CASE("the touch's weight moves the velocities between, not the ends") {
    const models::TouchConfig even;
    const models::TouchConfig heavy{.weight = 1.0};
    const models::TouchConfig light{.weight = -1.0};
    for (const int midi : {16, 64, 100}) {
        INFO("velocity " << midi);
        CHECK(models::hammerSpeed(heavy, velocity(midi)) <
              models::hammerSpeed(even, velocity(midi)));
        CHECK(models::hammerSpeed(light, velocity(midi)) >
              models::hammerSpeed(even, velocity(midi)));
    }
    for (const int midi : {1, 127}) {
        CHECK_THAT(models::hammerSpeed(heavy, velocity(midi)),
                   WithinRel(models::hammerSpeed(light, velocity(midi)), 1e-6));
    }
    // Speeds only rise with velocity.
    for (const auto& touch : {even, heavy, light}) {
        for (int midi = 1; midi < 127; ++midi) {
            CHECK(models::hammerSpeed(touch, velocity(midi + 1)) >
                  models::hammerSpeed(touch, velocity(midi)));
        }
    }
}

TEST_CASE("the touch is checked") {
    const auto fixed = models::validate(
        models::TouchConfig{.slowestHammer = 0.0, .fastestHammer = 50.0, .weight = 3.0}, "touch.");
    CHECK(fixed.errors.size() == 3);
    CHECK(fixed.config->slowestHammer == models::TouchConfig{}.slowestHammer);
    CHECK(fixed.config->fastestHammer == models::TouchConfig{}.fastestHammer);
    CHECK(fixed.config->weight == 0.0);
    CHECK(models::validate(models::TouchConfig{}).errors.empty());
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
    CHECK(contact(36, 1.0F) < 0.006);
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
    models::PianoConfig fastest = models::testing::testConfig();
    fastest.touch.fastestHammer = 12.0;
    for (const auto& config : {models::testing::testConfig(), fastest}) {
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
                    0.5 * hammer.mass * config.touch.fastestHammer * config.touch.fastestHammer;
                const double left =
                    0.5 * hammer.mass * after.state.hammer.speed * after.state.hammer.speed;
                INFO("rate " << rate << ", note " << note);
                CHECK(stringEnergy(after, mu, length, rate) + left <= brought * 1.01);
                // And up to C7 it took some of it: the strike really happened. The treble's
                // hammers (about 6 g, Chabassier and Duruflé's) strike so near the strings' end
                // that they bounce off keeping most of what they brought: at C6 the strings take
                // about 4%, at C7 1.5%. C8, struck 3 mm from its end, takes less still, and so
                // does C7 at 8 kHz, with only its fundamental to take it.
                if (note <= 96 && rate > 8'000.0) {
                    CHECK(stringEnergy(after, mu, length, rate) > brought * 0.01);
                }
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

TEST_CASE("the lossy strike needs no more substeps: eight times as many change it little") {
    // The felt's loss is worked out against its own push, so the contact's turn alone sets the
    // substeps. Struck with eight times as many, the hammer leaves as fast, as late, and the
    // string's partials come out as loud.
    for (const int note : {21, 45, 60, 84, 108}) {
        for (const float velocity : {0.2F, 1.0F}) {
            const auto fresh = stringFor(note, models::testing::testConfig(), 48'000.0);
            auto fine = fresh;
            fine.coeffs.hammer.substeps *= 8;
            fine.coeffs.hammer.step /= 8.0;
            for (auto& mode : fine.coeffs.strikeModes) {
                // Each mode turns (and decays) an eighth as far a substep.
                const double radius = std::pow(std::hypot(mode.cosStep, mode.sinStep), 1.0 / 8.0);
                const double angle = std::atan2(mode.sinStep, mode.cosStep) / 8.0;
                mode.cosStep = radius * std::cos(angle);
                mode.sinStep = radius * std::sin(angle);
            }
            const auto coarse = struck(fresh, velocity);
            const auto finer = struck(fine, velocity);
            INFO("note " << note << ", velocity " << velocity);
            CHECK_THAT(coarse.state.hammer.speed, WithinRel(finer.state.hammer.speed, 0.03));
            CHECK_THAT(static_cast<double>(coarse.state.hammer.samples),
                       WithinRel(static_cast<double>(finer.state.hammer.samples), 0.03));
            // The first four partials' modes, each string's, as loud against the loudest of them
            // (their phases differ by however much later one hammer left), within 4%: C8 struck
            // softly, whose hammer bounces off within a few samples, sits at about 3.7%, and
            // moves by most of a percent as its strings' losses change by a fraction of one.
            const auto size = [](const auto& mode) { return std::hypot(mode.cos, mode.sin); };
            double loudest = 0.0;
            for (std::size_t n = 0; n < 4 * fresh.coeffs.strings; ++n) {
                loudest = std::max(loudest, static_cast<double>(size(finer.state.modes.at(n))));
            }
            for (std::size_t n = 0; n < 4 * fresh.coeffs.strings; ++n) {
                INFO("mode " << n);
                CHECK_THAT(static_cast<double>(size(coarse.state.modes.at(n))),
                           WithinAbs(size(finer.state.modes.at(n)), 0.04 * loudest));
            }
        }
    }
}

TEST_CASE("a change to the felt's exponent mid-strike doesn't jolt the hammer") {
    // The felt's loss works from how fast x^p changes; the last x^p is kept in the old exponent,
    // so a new exponent re-expresses it rather than reading the change as a sudden squash.
    const models::PianoConfig config = models::testing::testConfig();
    models::PianoConfig harder = config;
    // 0.3 flatter than its own, as far as a slider might move it in one go: harder at a squash
    // well under a metre, so x^p jumps up, and misread as a sudden squash it would fling the
    // hammer.
    harder.hammer.feltExponent =
        ec::Curve{{ec::lowestNote, models::hammerFor(config.hammer, 36).exponent - 0.3}};
    const auto fresh = stringFor(36, harder, 48'000.0);
    auto key = models::strike(stringFor(36, config, 48'000.0), 1.0F);
    std::array<float, 1> sample{};
    for (int i = 0; i < 20; ++i) {
        key = models::renderAdd(key, models::testing::atBridge(sample));
    }
    REQUIRE(key.state.hammer.flying);
    // A sample on, the hammer much as it would have been: its speed and the felt's push.
    const auto kept = models::renderAdd(key, models::testing::atBridge(sample));
    key = models::renderAdd(models::adopt(key, fresh), models::testing::atBridge(sample));
    CHECK_THAT(key.state.hammer.speed, WithinRel(kept.state.hammer.speed, 0.05));
    CHECK_THAT(key.state.hammer.force, WithinRel(kept.state.hammer.force, 0.25));
}
