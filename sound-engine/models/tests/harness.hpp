#pragma once

// A lightweight harness for driving the engine in tests, without the audio service: build a
// configuration from the built-in defaults, override what the test cares about, validate it,
// and make the keyboard. Tests use the same entry points the audio service will.

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

/// Test helpers for the models library.
namespace pianolab::models::testing {

/// The sample rate the tests render at, in hertz.
inline constexpr double sampleRate = 48'000.0;
/// The block size the tests render in, in samples.
inline constexpr std::size_t blockSize = 256;

/// The built-in configuration with the test sample rate and block size, and one string a key:
/// most tests check a string's own physics, which a key's other strings would blur. The unison
/// tests set the stringing themselves (see `unisonConfig`).
inline PianoConfig testConfig() {
    PianoConfig config;
    config.render.sampleRate = sampleRate;
    config.render.maxBlock = blockSize;
    config.string.strings = {{engine_core::lowestNote, 1.0}};
    return config;
}

/// The test configuration strung as the built-in piano is: one, two or three strings a key.
inline PianoConfig unisonConfig() {
    PianoConfig config = testConfig();
    config.string.strings = StringConfig{}.strings;
    return config;
}

/// A keyboard built from `config` (by default `testConfig()`), on the built-in board, heard at
/// the bridges: each key's force there, in newtons, which is what a string's own tests measure.
/// Fails the test if the configuration needed any fixing, so tests can't silently run on replaced
/// values.
inline StringKeyboard makeTestKeyboard(const PianoConfig& config = testConfig()) {
    const auto validated = validate(config);
    REQUIRE(validated.errors.empty());
    return makeStringKeyboard(validated.config, &pianolab::testing::builtInBoard());
}

/// The whole piano built from `config`, on the built-in board, as you hear it.
inline PianoKeyboard makeTestPiano(const PianoConfig& config = testConfig()) {
    const auto validated = validate(config);
    REQUIRE(validated.errors.empty());
    return makePianoKeyboard(validated.config, &pianolab::testing::builtInBoard());
}

/// Renders `length` samples of `keyboard` heard at the bridges (`renderOffline`): the keys'
/// force there, which both channels carry alike.
inline std::vector<float> renderBridge(StringKeyboard& keyboard,
                                       std::span<const engine_core::TimedEvent> events,
                                       std::size_t length) {
    return engine_core::renderOffline(keyboard, events, length).left;
}

/// The loudest force on its bridge, in newtons, of `note` struck alone as hard as it goes on a
/// keyboard built from `config`, over its first tenth of a second. A key's strength is its own
/// (its strings, hammer and board), so tests of how a sound moves measure against this.
inline double struckPeak(const PianoConfig& config, int note) {
    auto keyboard = makeTestKeyboard(config);
    const std::array events{engine_core::noteOn(0, note, 1.0F)};
    const auto out = renderBridge(keyboard, events, static_cast<std::size_t>(0.1 * sampleRate));
    double peak = 0.0;
    for (const float sample : out) {
        peak = std::max(peak, std::abs(static_cast<double>(sample)));
    }
    return peak;
}

/// Where a string renders its force on the bridge on its own: `out`, with room beside it for
/// what's heard directly, which a string heard at its bridge never adds to.
inline engine_core::KeySound atBridge(std::span<float> out) {
    thread_local std::vector<float> left;
    thread_local std::vector<float> right;
    left.assign(out.size(), 0.0F);
    right.assign(out.size(), 0.0F);
    return {
        .body = out, .heard = {.left = std::span(left), .right = std::span(right)}, .drive = {}};
}

} // namespace pianolab::models::testing
