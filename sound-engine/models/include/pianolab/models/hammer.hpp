#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>

/// The hammer: a mass covered in felt, flying into the string and bouncing off it. The string
/// itself (see `string_key.hpp`) works out the strike, sample by sample, against the moving string;
/// this file holds the hammers' settings.
///
/// - **The felt** pushes back harder the more it's squashed: force = K (x^p + tau d(x^p)/dt), x
///   its compression, K its stiffness, p its exponent (Hall and Askenfelt measured p from about
///   1.5 to 3.5; bass felt is thicker and softer, with a lower p) and tau its loss (step 7.2). So a
///   faster hammer squashes it further, where it's stiffer: the contact gets shorter and the tone
///   brighter, as well as louder. The loss makes the felt hysteretic, as real felt is: it pushes
///   harder going in than coming out, and takes some of the strike's energy. It doesn't round
///   off the strike, though: the extra force going in steepens its rise (step 7.2 measured it
///   brightening the tone); the softer bass felt and the heavier hammers are what darken it. It's
///   Stulov's hysteretic felt (JASA 97(4), 1995) for a memory short against the contact, as
///   Chabassier and Duruflé use it. The felt never pulls: the force stops at zero.
/// - **The strike position:** a string struck at a fraction b of its length can't sound the
///   partials with a node there (struck at 1/8, the 8th, 16th, ... vanish), and those near them are
///   weak.
/// - **The hammer's speed** comes from the key's velocity through the touch (`TouchConfig`): the
///   speeds from the slowest to the fastest are spaced by a constant ratio, so each step of
///   velocity adds the same number of decibels, as a note's peak rises in proportion to the
///   hammer's speed. Its weight bends that curve, lighter or heavier.
///
/// Sources: the felt's law, Chaigne and Askenfelt, "Numerical simulations of piano strings. I and
/// II", JASA 95(2) and 95(3), 1994, and its losses, Stulov, JASA 97(4), 1995; each key's hammer
/// (mass, stiffness, exponent, loss), Chabassier and Duruflé, "Physical parameters for piano
/// modeling", INRIA RT-425, 2012, fitted to a Steinway D (their formula for the loss has a sign
/// slip: their tables give R/K = 10^(-0.04366 i - 2.294), i the key from 1); hammer speeds
/// of about 0.1 m/s (pianissimo) to 7 m/s (fortissimo), Boutillon, JASA 83(2), 1988; the strike
/// position, Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed., ch. 12; a note's
/// peak in proportion to the hammer's speed, Goebl, Bresin and Galembo, JASA 118(2), 2005.
namespace pianolab::models {

/// The hammers' settings. Each is a curve along the keyboard (see `engine_core::Curve`). The
/// defaults are the built-in settings: Chabassier and Duruflé's Steinway D hammers (step 7.2),
/// fitted to the references within physical bounds (step 7.5, `npm run fit`, and again in 8.1,
/// after 6.6's sympathy): each curve but the felt's loss theirs times a smooth ratio along the
/// keyboard, held flat beyond A1 and A6, where no reference judges it. Before 7.2, Chaigne and
/// Askenfelt's at C2, C4 and C7, about a third as heavy, without loss.
struct HammerConfig {
    /// Where the hammer strikes, as a fraction of the string's speaking length from its end.
    engine_core::Curve strikePosition{{engine_core::lowestNote, 0.1077},
                                      {33, 0.0978},
                                      {45, 0.09611},
                                      {57, 0.09217},
                                      {60, 0.09088},
                                      {69, 0.08628},
                                      {81, 0.07883},
                                      {93, 0.07029},
                                      {engine_core::highestNote, 0.06237}};
    /// The hammer's mass, in grams: falling from 10.7 g at A0 to 5.8 g at C8.
    engine_core::Curve mass{{engine_core::lowestNote, 10.71},
                            {33, 10.02},
                            {45, 10.2},
                            {57, 9.889},
                            {60, 9.739},
                            {69, 9.132},
                            {81, 8.019},
                            {93, 6.698},
                            {engine_core::highestNote, 5.786}};
    /// The felt's stiffness K, in newtons per metre to the power p: its force at a compression x
    /// is K x^p. Rising nearly by the same ratio each key.
    engine_core::Curve feltStiffness{{engine_core::lowestNote, 3.507e7},
                                     {33, 1.522e8},
                                     {45, 5.143e8},
                                     {57, 1.969e9},
                                     {60, 2.809e9},
                                     {69, 8.544e9},
                                     {81, 4.199e10},
                                     {93, 2.338e11},
                                     {engine_core::highestNote, 1.464e12}};
    /// The felt's exponent p: how much stiffer it gets as it's squashed. 1 is a plain spring.
    engine_core::Curve feltExponent{{engine_core::lowestNote, 1.955},
                                    {33, 1.903},
                                    {36, 1.961},
                                    {45, 2.137},
                                    {57, 2.357},
                                    {60, 2.403},
                                    {69, 2.55},
                                    {81, 2.758},
                                    {84, 2.804},
                                    {93, 2.935},
                                    {engine_core::highestNote, 3.415}};
    /// The felt's loss tau, in seconds: how much harder it pushes going in than coming out
    /// (Chabassier and Duruflé's R over K). Falling by the same ratio each key: the bass's thick
    /// felt is the lossiest. Not fitted (step 7.5): within a factor of 2 it moves none of the
    /// compared measurements by more than an eighth of a margin, so they can't tell its value.
    engine_core::Curve feltLoss{{engine_core::lowestNote, 4.59e-3},
                                {engine_core::highestNote, 7.31e-7}};
    /// How unevenly the hammer meets a key's strings, in percent: the typical difference between
    /// the force two of them take (step 9.1, see `strikeWeights`). Strings never sit exactly level
    /// under a hammer: a tenth of a millimetre against a squash of about a millimetre, the felt's
    /// force growing as about its 2.5th power, is about 20%, though no source measures it. Built
    /// in at its least for now, 0.01%, even to a hundredth of a percent (the owner's choice was 0;
    /// a curve's values must be positive, as it's drawn through their logarithms): the references
    /// measure the piano closest without it, as an uneven strike leaves more in the strings moving
    /// against each other, which ring on, and the middle's upper partials already fall too slowly
    /// (step 9.1). Once each string's own loss is right, it's measured again.
    engine_core::Curve unevenness{{engine_core::lowestNote, 0.01}};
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
        .integer = false,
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
        .integer = false,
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
        .integer = false,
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
        .integer = false,
    },
    engine_core::CurveField<HammerConfig>{
        .name = "feltLoss",
        .member = &HammerConfig::feltLoss,
        .min = 1e-9,
        .max = 0.1,
        .unit = "s",
        .description = "Loss tau of each hammer's felt (force K (x^p + tau d(x^p)/dt)): more takes "
                       "more of the strike's energy",
        .replacesLow = {},
        .replacesHigh = {},
        .integer = false,
    },
    engine_core::CurveField<HammerConfig>{
        .name = "unevenness",
        .member = &HammerConfig::unevenness,
        .min = 0.01,
        .max = 60.0,
        .unit = "%",
        .description = "How unevenly each hammer strikes its key's strings: the typical difference "
                       "in force between two of them",
        .replacesLow = {},
        .replacesHigh = {},
        .integer = false,
    },
};

/// The touch: how a key's velocity becomes its hammer's speed. It belongs to the keyboard played,
/// not to the piano's sound, and is the same for every key. The defaults are the built-in touch,
/// even in decibels: pianissimo as Goebl, Bresin and Galembo measured it (JASA 118(2), 2005: 0.25
/// m/s), fortissimo as Boutillon did (JASA 83(2), 1988: up to 6.83 m/s). Boutillon's slowest,
/// 0.11 m/s, left the treble's pianissimo barely audible, as the felt's hardening makes the top's
/// soft notes quieter still.
struct TouchConfig {
    /// The hammer's speed at velocity 1, in metres per second.
    double slowestHammer = 0.25;
    /// The hammer's speed at velocity 127, in metres per second. Each key is scaled so it peaks
    /// at `string.gain` at this speed.
    double fastestHammer = 6.0;
    /// How heavy the touch is: 0 is even in decibels; above 0 the loud notes need more force,
    /// below 0 less.
    double weight = 0.0;
};

/// Every `TouchConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple touchConfigFields{
    engine_core::Field<TouchConfig, double>{
        .name = "slowestHammer",
        .member = &TouchConfig::slowestHammer,
        .min = 0.01,
        .max = 12.0,
        .unit = "m/s",
        .description = "Hammer speed at the softest velocity",
    },
    engine_core::Field<TouchConfig, double>{
        .name = "fastestHammer",
        .member = &TouchConfig::fastestHammer,
        .min = 0.01,
        .max = 12.0,
        .unit = "m/s",
        .description = "Hammer speed at the loudest velocity, which peaks at string.gain",
    },
    engine_core::Field<TouchConfig, double>{
        .name = "weight",
        .member = &TouchConfig::weight,
        .min = -1.0,
        .max = 1.0,
        .unit = "",
        .description =
            "How heavy the touch feels: above 0 loud notes need more force, below 0 less",
    },
};

/// Validates a touch. Always returns a usable one: out-of-range values are replaced with the
/// built-in defaults, each reported as an `Error` prefixed with `prefix`.
[[nodiscard]] engine_core::Validated<TouchConfig> validate(const TouchConfig& config,
                                                           std::string_view prefix = "");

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
    double loss = 0.0;      ///< the felt's tau, in seconds
};

/// MIDI `note`'s hammer.
[[nodiscard]] Hammer hammerFor(const HammerConfig& config, int note) noexcept;

/// The most strings a key has.
inline constexpr std::size_t maxStrings = 3;

/// A hammer that strikes every string alike: each takes a weight of 1.
inline constexpr std::array<double, maxStrings> evenStrike = [] {
    std::array<double, maxStrings> weights{};
    weights.fill(1.0);
    return weights;
}();

/// How MIDI `note`'s hammer shares its blow among the key's `strings` strings: a weight each, the
/// first `strings` of them averaging 1, the rest 0 (step 9.1). A real hammer never meets its
/// strings quite level, so each takes a little more or less than the others. Each weight is drawn
/// once for the key from a fixed seed, evenly within 1.5 times `unevenness` (as a fraction) of 1,
/// which puts two of them that far apart on average, and then scaled so they average 1: every
/// render is the same, and each key has its own. One string takes it all.
[[nodiscard]] std::array<double, maxStrings> strikeWeights(const HammerConfig& config,
                                                           std::size_t strings, int note) noexcept;

/// The hammer's speed, in metres per second, for a key struck at `velocity` (0-1, a MIDI velocity
/// over 127) through `touch`. MIDI velocity 1 gives the slowest hammer and 127 the fastest; between
/// them, with x the velocity's share of the way from 1 to 127, the speed is
/// slowest (fastest / slowest)^(x^g), g = 4^weight. Velocities outside the range are held to it.
[[nodiscard]] double hammerSpeed(const TouchConfig& touch, float velocity) noexcept;

/// The fastest hammer `touch` can throw, in metres per second: each key is scaled so it peaks at
/// its gain at this speed, and its strike is solved finely enough to stay stable at it.
[[nodiscard]] double topSpeed(const TouchConfig& touch) noexcept;

} // namespace pianolab::models
