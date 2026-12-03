#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>

#include <string_view>
#include <tuple>

/// The hammer: a mass covered in felt, flying into the string and bouncing off it. The string
/// itself (see `string_key.hpp`) works out the strike, sample by sample, against the moving string;
/// this file holds the hammers' settings.
///
/// - **The felt** pushes back harder the more it's squashed: force = K x^p, x its compression, K
///   its stiffness and p its exponent (Hall and Askenfelt measured p from about 1.5 to 3.5; bass
///   felt is thicker and softer, with a lower p). So a faster hammer squashes it further, where
///   it's stiffer: the contact gets shorter and the tone brighter, as well as louder.
/// - **The strike position:** a string struck at a fraction b of its length can't sound the
///   partials with a node there (struck at 1/8, the 8th, 16th, ... vanish), and those near them are
///   weak.
/// - **The hammer's speed** comes from the key's velocity: a straight line from `slowestHammer` to
///   `fastestHammer` until step 4.5 gives it an adjustable curve.
///
/// Sources: the felt's law, its exponents and the hammers' masses and stiffnesses, Chaigne and
/// Askenfelt, "Numerical simulations of piano strings. I and II", JASA 95(2) and 95(3), 1994 (their
/// C2, C4 and C7 hammers, from Hall and Askenfelt's measurements, JASA 83(4), 1988); hammer speeds
/// of about 0.1 m/s (pianissimo) to 7 m/s (fortissimo), Boutillon, JASA 83(2), 1988; the strike
/// position, Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed., ch. 12.
namespace pianolab::models {

/// The hammers' settings. Each is a curve along the keyboard (see `engine_core::Curve`). The
/// defaults are the built-in settings: Chaigne and Askenfelt's hammers at C2, C4 and C7, level
/// beyond them.
struct HammerConfig {
    /// Where the hammer strikes, as a fraction of the string's speaking length from its end.
    engine_core::Curve strikePosition{{engine_core::lowestNote, 0.125},
                                      {engine_core::highestNote, 0.0625}};
    /// The hammer's mass, in grams.
    engine_core::Curve mass{{36, 4.9}, {60, 2.97}, {96, 2.2}};
    /// The felt's stiffness K, in newtons per metre to the power p: its force at a compression x
    /// is K x^p.
    engine_core::Curve feltStiffness{{36, 4e8}, {60, 4.5e9}, {96, 1e12}};
    /// The felt's exponent p: how much stiffer it gets as it's squashed. 1 is a plain spring.
    engine_core::Curve feltExponent{{36, 2.3}, {60, 2.5}, {96, 3.0}};
};

/// Every `HammerConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple hammerConfigFields{
    engine_core::CurveField<HammerConfig>{
        .name = "strikePosition",
        .member = &HammerConfig::strikePosition,
        .min = 0.02,
        .max = 0.5,
        .unit = "",
        .description = "Where each hammer strikes, as a fraction of the string's length",
        .replacesLow = "strikePositionLow",
        .replacesHigh = "strikePositionHigh",
    },
    engine_core::CurveField<HammerConfig>{
        .name = "mass",
        .member = &HammerConfig::mass,
        .min = 0.5,
        .max = 50.0,
        .unit = "g",
        .description = "Mass of each hammer: heavier stays on the string longer, darker",
        .replacesLow = "massLow",
        .replacesHigh = "massHigh",
    },
    engine_core::CurveField<HammerConfig>{
        .name = "feltStiffness",
        .member = &HammerConfig::feltStiffness,
        .min = 1e3,
        .max = 1e15,
        .unit = "N/m^p",
        .description = "Stiffness K of each hammer's felt (force K x^p): harder is brighter",
        .replacesLow = {},
        .replacesHigh = {},
    },
    engine_core::CurveField<HammerConfig>{
        .name = "feltExponent",
        .member = &HammerConfig::feltExponent,
        .min = 1.0,
        .max = 5.0,
        .unit = "",
        .description = "Exponent p of each hammer's felt: higher brightens loud notes more",
        .replacesLow = {},
        .replacesHigh = {},
    },
};

/// The hammer's speed at the softest and the loudest velocity, in metres per second.
inline constexpr double slowestHammer = 0.1;
inline constexpr double fastestHammer = 6.0;

/// Validates a hammer configuration. Always returns a usable one: out-of-range values are
/// replaced with the built-in defaults, each reported as an `Error` prefixed with `prefix`.
[[nodiscard]] engine_core::Validated<HammerConfig> validate(const HammerConfig& config,
                                                            std::string_view prefix = "");

/// Where the hammer strikes MIDI `note`'s string, as a fraction of its length.
[[nodiscard]] double strikePosition(const HammerConfig& config, int note) noexcept;

/// One key's hammer, in SI units.
struct Hammer {
    double mass = 0.0;      ///< kg
    double stiffness = 0.0; ///< the felt's K, in N/m^p
    double exponent = 1.0;  ///< the felt's p
};

/// MIDI `note`'s hammer.
[[nodiscard]] Hammer hammerFor(const HammerConfig& config, int note) noexcept;

/// The hammer's speed, in metres per second, for a key struck at `velocity` (0-1): a straight line
/// from `slowestHammer` to `fastestHammer`. Velocities outside 0-1 are held to it.
[[nodiscard]] double hammerSpeed(float velocity) noexcept;

} // namespace pianolab::models
