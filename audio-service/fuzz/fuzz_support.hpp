#pragma once

// What the fuzz targets share: libFuzzer's entry point, and a check that stops the run with a
// message when a property fails (libFuzzer saves the input that did it).

#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/performance.hpp>
#include <pianolab/music_io/reading.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <print>
#include <span>
#include <string_view>

namespace pianolab::fuzzing {

/// The fuzzer's input as bytes.
inline std::span<const std::byte> bytes(const std::uint8_t* data, std::size_t size) {
    return {reinterpret_cast<const std::byte*>(data), size};
}

/// The fuzzer's input as text.
inline std::string_view text(const std::uint8_t* data, std::size_t size) {
    return {reinterpret_cast<const char*>(data), size};
}

/// Stops the run when `holds` is false: a property of the code under test failed.
inline void check(bool holds, std::string_view what) {
    if (!holds) {
        std::println(stderr, "property failed: {}", what);
        std::abort();
    }
}

/// Validates a reading as `piano-lab render` does, and checks what validation promises: every
/// event at a real time from the start up to the longest allowed, in order.
inline void checkReading(const std::expected<music_io::Reading, engine_core::Error>& reading) {
    if (!reading) {
        return;
    }
    const auto validated = engine_core::validate(reading->performance);
    double previous = 0.0;
    for (const auto& event : (*validated.config).events) {
        check(std::isfinite(event.seconds) && event.seconds >= previous &&
                  event.seconds <= engine_core::maxPerformanceSeconds,
              "a validated performance is in order, within its time limits");
        previous = event.seconds;
    }
}

} // namespace pianolab::fuzzing

/// libFuzzer calls this with each input. Returns 0 (non-zero values are reserved).
// NOLINTNEXTLINE(readability-identifier-naming): the name libFuzzer looks for
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);
