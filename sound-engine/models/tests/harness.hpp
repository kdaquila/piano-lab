#pragma once

// A lightweight harness for driving the engine in tests, without the audio service: build a
// configuration from the built-in defaults, override what the test cares about, validate it,
// and make the keyboard. Tests use the same entry points the audio service will.

#include <pianolab/models/piano_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>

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

/// A keyboard built from `config` (by default `testConfig()`), on the built-in board. Fails the
/// test if the configuration needed any fixing, so tests can't silently run on replaced values.
inline PianoKeyboard makeTestKeyboard(const PianoConfig& config = testConfig()) {
    const auto validated = validate(config);
    REQUIRE(validated.errors.empty());
    return makePianoKeyboard(validated.config, &pianolab::testing::builtInBoard());
}

} // namespace pianolab::models::testing
