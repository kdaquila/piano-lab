#pragma once

#include <pianolab/engine_core/config.hpp>

#include <string_view>
#include <tuple>

namespace pianolab::engine_core {

/// How the keyboard is tuned. The defaults are the built-in settings.
struct TuningConfig {
    /// The pitch of A4 (MIDI note 69) in hertz. 440 Hz is standard concert pitch.
    double a4Hz = 440.0;
    /// How much of the stretch an aural tuner would give the piano (see the models' stretch
    /// tuning): 0 is strict equal temperament, 1 the stretch that lines up its octaves' partials.
    double stretch = 1.0;
    /// Which partials the lowest octaves are tuned to line up, as the upper note's partial
    /// number: 1 tunes the lower note's 2nd partial to the upper note's 1st (a 2:1 octave), 2 a
    /// 4:2, 3 a 6:3, and values between are a blend. Toward the top it eases to 2:1, as the ear
    /// hears a high note's pitch in its first partial. The default, 4.5, is Rigaud et al.'s
    /// typical tuning (their kappa = 3.5): wide octaves in the bass.
    double bassOctave = 4.5;
};

/// Every `TuningConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple tuningConfigFields{
    Field<TuningConfig, double>{
        .name = "a4Hz",
        .member = &TuningConfig::a4Hz,
        .min = 380.0,
        .max = 500.0,
        .unit = "Hz",
        .description = "Pitch of A4; 440 Hz is standard concert pitch",
    },
    Field<TuningConfig, double>{
        .name = "stretch",
        .member = &TuningConfig::stretch,
        .min = 0.0,
        .max = 2.0,
        .unit = "",
        .description = "Stretch tuning: 0 is equal temperament, 1 lines up the octaves' partials",
    },
    Field<TuningConfig, double>{
        .name = "bassOctave",
        .member = &TuningConfig::bassOctave,
        .min = 1.0,
        .max = 8.0,
        .unit = "",
        .description =
            "Octave type in the bass: 1 is 2:1, 2 is 4:2, 3 is 6:3; wider stretches more",
    },
};

/// Validates a tuning configuration. Always returns a usable one: out-of-range values are
/// replaced with the built-in defaults, each reported as an `Error` prefixed with `prefix`.
[[nodiscard]] Validated<TuningConfig> validate(const TuningConfig& config,
                                               std::string_view prefix = "");

/// The frequency of a MIDI note in 12-tone equal temperament, given the pitch of A4 in hertz.
///
/// f = a4 * 2^((note - 69) / 12). The piano itself is stretch-tuned from this, by its strings'
/// stiffness (see `pianolab/models/stretch_tuning.hpp`).
[[nodiscard]] double equalTemperament(int note, double a4Hz) noexcept;

} // namespace pianolab::engine_core
