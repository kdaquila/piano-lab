#pragma once

#include <pianolab/engine_core/config.hpp>

#include <string_view>
#include <tuple>

/// The hammer: where it strikes each string, and how long its felt stays on the string. Together
/// they set how loud each of the string's partials starts.
///
/// - **Strike position:** a string struck at a fraction b of its length can't sound the partials
///   with a node there (struck at 1/8, the 8th, 16th, ... vanish), and those near them are weak:
///   partial n starts in proportion to sin(n pi b).
/// - **The felt's contact:** a hammer of mass m on felt of stiffness K stays on the string for
///   about pi sqrt(m / K), half a period of the mass bouncing on the felt. A force pulse that long
///   can't drive partials much faster than it: their levels fall by 12 dB an octave above
///   1 / (2 x contact). This uses that smooth fall, the envelope of a half-sine pulse's spectrum,
///   without the pulse's sharp nulls: a real contact isn't an exact half-sine, and the nulls
///   would silence whole partials, the fundamental of some treble keys among them.
///
/// Milestone 4 keeps these settings, makes the felt nonlinear (harder the more it's squashed, so
/// the tone brightens with velocity) and solves the strike sample by sample.
///
/// Sources: strike position and partial levels, Fletcher and Rossing, "The Physics of Musical
/// Instruments", 2nd ed., ch. 2 and 12; contact time and effective stiffness (K = m pi^2 / t^2),
/// hammer masses of about 11 g in the bass to 3.5 g in the treble and contacts of about 4 ms to
/// under 1 ms, Askenfelt (ed.), "Five Lectures on the Acoustics of the Piano", KTH, 1990 (the
/// lectures by Conklin, Askenfelt and Hall). The defaults are voicing starting points.
namespace pianolab::models {

/// The hammers' settings. Each is set at the bottom (A0) and top (C8) of the keyboard and spread
/// between on a log scale. The defaults are the built-in settings.
struct HammerConfig {
    /// Where the hammer strikes, as a fraction of the string's speaking length from its end.
    double strikePositionLow = 0.125;
    double strikePositionHigh = 0.0625;
    /// The hammer's mass, in grams.
    double massLow = 11.0;
    double massHigh = 3.5;
    /// The felt's stiffness, in newtons per metre. With the masses, sets the contact: 4 ms at
    /// A0 and 0.7 ms at C8 by default.
    double stiffnessLow = 6'800.0;
    double stiffnessHigh = 70'000.0;
};

/// Every `HammerConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple hammerConfigFields{
    engine_core::Field<HammerConfig, double>{
        .name = "strikePositionLow",
        .member = &HammerConfig::strikePositionLow,
        .min = 0.02,
        .max = 0.5,
        .unit = "",
        .description = "Where the hammer strikes A0, as a fraction of the string's length",
    },
    engine_core::Field<HammerConfig, double>{
        .name = "strikePositionHigh",
        .member = &HammerConfig::strikePositionHigh,
        .min = 0.02,
        .max = 0.5,
        .unit = "",
        .description = "Where the hammer strikes C8, as a fraction of the string's length",
    },
    engine_core::Field<HammerConfig, double>{
        .name = "massLow",
        .member = &HammerConfig::massLow,
        .min = 1.0,
        .max = 50.0,
        .unit = "g",
        .description = "Mass of the A0 hammer: heavier stays on the string longer, darker",
    },
    engine_core::Field<HammerConfig, double>{
        .name = "massHigh",
        .member = &HammerConfig::massHigh,
        .min = 1.0,
        .max = 50.0,
        .unit = "g",
        .description = "Mass of the C8 hammer: heavier stays on the string longer, darker",
    },
    engine_core::Field<HammerConfig, double>{
        .name = "stiffnessLow",
        .member = &HammerConfig::stiffnessLow,
        .min = 100.0,
        .max = 10'000'000.0,
        .unit = "N/m",
        .description = "Stiffness of the A0 hammer's felt: harder leaves the string sooner, "
                       "brighter",
    },
    engine_core::Field<HammerConfig, double>{
        .name = "stiffnessHigh",
        .member = &HammerConfig::stiffnessHigh,
        .min = 100.0,
        .max = 10'000'000.0,
        .unit = "N/m",
        .description = "Stiffness of the C8 hammer's felt: harder leaves the string sooner, "
                       "brighter",
    },
};

/// Validates a hammer configuration. Always returns a usable one: out-of-range values are
/// replaced with the built-in defaults, each reported as an `Error` prefixed with `prefix`.
[[nodiscard]] engine_core::Validated<HammerConfig> validate(const HammerConfig& config,
                                                            std::string_view prefix = "");

/// `low` at A0 and `high` at C8, spread evenly between on a log scale, for MIDI `note`. Both
/// must be positive.
[[nodiscard]] double alongKeyboard(double low, double high, int note) noexcept;

/// Where the hammer strikes MIDI `note`'s string, as a fraction of its length.
[[nodiscard]] double strikePosition(const HammerConfig& config, int note) noexcept;

/// How long MIDI `note`'s hammer stays on the string, in seconds: pi sqrt(mass / stiffness).
[[nodiscard]] double contactTime(const HammerConfig& config, int note) noexcept;

/// How strongly a strike at `position` (a fraction of the string's length), with a contact of
/// `contact` seconds, starts partial `number` (1 is the fundamental) sounding at `frequency`
/// hertz, before the string's level is set. Negative when the partial starts in opposite phase.
[[nodiscard]] double partialStrength(double position, double contact, int number,
                                     double frequency) noexcept;

} // namespace pianolab::models
