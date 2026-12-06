#pragma once

#include <pianolab/engine_core/config.hpp>

#include <cstddef>
#include <cstdint>
#include <tuple>

namespace pianolab::engine_core {

/// Which of the CPU's vector instructions the engine may use. Standard C++ can't ask the CPU what
/// it has, so the program that runs the engine asks and says (the audio service does, at start).
/// The sound is the same whichever is used, sample for sample; only the speed differs.
enum class VectorUnit : std::uint8_t {
    Plain, ///< any x86-64 CPU (or any other): what the compiler uses without being told more
    Avx2,  ///< AVX2: 8 numbers an instruction, on nearly every x86-64 CPU since 2013
};

/// How the engine renders audio. The defaults are the built-in settings.
struct RenderConfig {
    /// Samples per second of the output.
    double sampleRate = 48'000.0;
    /// The longest stretch of samples handed to a key model at once. Longer blocks are split.
    std::size_t maxBlock = 512;
    /// The vector instructions the engine may use. Not a setting: it's what the CPU running the
    /// engine has, so it isn't declared below, and settings never reach it.
    VectorUnit vectorUnit = VectorUnit::Plain;
};

/// Every `RenderConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple renderConfigFields{
    Field<RenderConfig, double>{
        .name = "sampleRate",
        .member = &RenderConfig::sampleRate,
        .min = 8'000.0,
        .max = 384'000.0,
        .unit = "Hz",
        .description = "Samples per second of the audio output",
    },
    Field<RenderConfig, std::size_t>{
        .name = "maxBlock",
        .member = &RenderConfig::maxBlock,
        .min = 1,
        .max = 8'192,
        .unit = "samples",
        .description = "Longest stretch of samples rendered at once; longer blocks are split",
    },
};

/// Validates a render configuration. Always returns a usable one: out-of-range values are
/// replaced with the built-in defaults, each reported as an `Error` prefixed with `prefix`
/// (e.g. "render.").
[[nodiscard]] Validated<RenderConfig> validate(const RenderConfig& config,
                                               std::string_view prefix = "");

} // namespace pianolab::engine_core
