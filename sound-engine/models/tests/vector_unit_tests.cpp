// Engine-correctness tests for the vector units (step 6.1): the strings' innermost loops are built
// plain and allowed AVX2, and whichever runs, the piano sounds the same, sample for sample. The
// speed is the benchmark's to check (npm run benchmark).

#include "harness.hpp"

#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/cpu.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <tuple>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;

/// The number of samples in `s` seconds at the test sample rate.
std::size_t seconds(double s) {
    return static_cast<std::size_t>(std::lround(s * models::testing::sampleRate));
}

/// Two seconds of the built-in piano, strung as it is (one to three strings a key), rendered with
/// `unit`: keys across the keyboard at every loudness, the loud ones stretching their strings and
/// driving their longitudinal modes, under and after the pedal, released and re-struck.
std::vector<float> passage(ec::VectorUnit unit) {
    models::PianoConfig config = models::testing::unisonConfig();
    config.render.vectorUnit = unit;
    auto keyboard = models::testing::makeTestKeyboard(config);
    std::vector<ec::TimedEvent> events{
        ec::noteOn(0, 21, 1.0F),
        ec::noteOn(0, 33, 0.9F),
        ec::noteOn(17, 45, 1.0F),
        ec::noteOn(301, 60, 0.4F),
        ec::noteOn(302, 64, 0.7F),
        ec::noteOn(303, 67, 1.0F),
        ec::sustainPedal(seconds(0.3), true),
        ec::noteOn(seconds(0.35), 84, 0.8F),
        ec::noteOn(seconds(0.4), 96, 1.0F),
        ec::noteOn(seconds(0.45), 108, 0.6F),
        ec::noteOff(seconds(0.5), 60),
        ec::noteOff(seconds(0.5), 64),
        ec::noteOn(seconds(0.7), 64, 1.0F),
        ec::sustainPedal(seconds(1.0), false),
        ec::noteOff(seconds(1.2), 21),
        ec::noteOn(seconds(1.3), 21, 0.2F),
        ec::noteOff(seconds(1.5), 45),
        ec::noteOff(seconds(1.6), 96),
    };
    return models::testing::renderBridge(keyboard, events, seconds(2.0));
}

} // namespace

TEST_CASE("every key turns its modes with the vector unit the configuration names") {
    for (const ec::VectorUnit unit : {ec::VectorUnit::Plain, ec::VectorUnit::Avx2}) {
        models::PianoConfig config = models::testing::unisonConfig();
        config.render.vectorUnit = unit;
        const auto keyboard = models::testing::makeTestKeyboard(config);
        for (const auto& key : keyboard.keys) {
            CHECK(std::get<models::StringKey>(key).coeffs.vectorUnit == unit);
        }
    }
}

TEST_CASE("the AVX2 build sounds the same as the plain one, sample for sample") {
    if (!pianolab::testing::cpuHasAvx2()) {
        SKIP("this CPU has no AVX2");
    }
    const std::vector<float> plain = passage(ec::VectorUnit::Plain);
    const std::vector<float> avx2 = passage(ec::VectorUnit::Avx2);
    REQUIRE(plain.size() == avx2.size());
    std::size_t differing = 0;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        if (plain[i] != avx2[i]) {
            ++differing;
        }
    }
    CHECK(differing == 0);
    // And it isn't silence that matches.
    float loudest = 0.0F;
    for (const float sample : plain) {
        loudest = std::max(loudest, std::abs(sample));
    }
    CHECK(loudest > 0.01F);
}

TEST_CASE("the passage's loud strikes drive the longitudinal modes, so both kernels are compared") {
    // The comparison above covers the kernel's traced path and the drive only while some key's
    // stretch drives its longitudinal modes: its full-velocity A0 does.
    models::PianoConfig config = models::testing::unisonConfig();
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::vector<ec::TimedEvent> strike{ec::noteOn(0, 21, 1.0F)};
    std::ignore = models::testing::renderBridge(keyboard, strike, seconds(0.1));
    const auto& key = std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(21 - ec::lowestNote)));
    CHECK(key.state.longitudinal.count > 0);
    CHECK(key.state.longRinging);
}
