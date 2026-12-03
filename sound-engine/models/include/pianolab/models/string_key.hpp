#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/string_scales.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <tuple>

/// The modal string: each key's string as a sum of its modes (standing waves), each a damped
/// resonator with its own frequency and decay. A struck string rings out by itself while its key
/// is held, and the damper stops it when the key is released.
///
/// The modes are the string's partials, up to the `detail` setting and below the Nyquist
/// frequency, so nothing aliases. How loud each starts comes from the hammer (see `hammer.hpp`):
/// where it strikes and how long its felt stays on.
///
/// The string is stiff, as piano wire is, so its partials sit sharp of whole multiples of its
/// fundamental: partial n of a string pinned at both ends sounds at n f0 sqrt(1 + B n^2), where f0
/// is the fundamental a perfectly flexible string would have and B is the inharmonicity
/// coefficient (Fletcher, "Normal vibration frequencies of a stiff piano string", JASA 36(1),
/// 1964). The key's pitch is its first partial, so partial n sits at n sqrt((1 + B n^2) /
/// (1 + B)) times it. A pinned stiff string's mode shapes are still sines, so the hammer's strike
/// position silences the same partials as on a flexible string.
///
/// B comes from each key's string as designed (see `string_scales.hpp`): its speaking length L,
/// its steel core of diameter d and Young's modulus E, and on the bass strings a copper winding,
/// which adds weight but almost no stiffness. The tuner sets the tension T that brings the string
/// to its pitch: T = 4 mu (L f0)^2, mu its weight per metre and f0 its flexible-string fundamental.
/// Then B = pi^3 E d^4 / (64 T L^2) (Fletcher 1964). So B jumps where the bass bridge ends and
/// the strings get longer, and rises toward C8 as they get short, as measured on real pianos.
///
/// Sources: the modal approach (a string as a sum of exponentially decaying partials) follows
/// Bank, Zambon and Fontana, "A modal-based real-time piano synthesizer", IEEE Trans. Audio,
/// Speech and Language Processing 18(4), 2010. Decay times that shorten up the keyboard, and
/// undamped top strings, follow Chaigne and Askenfelt, "Numerical simulations of piano strings",
/// JASA 95(2) and 95(3), 1994, and Fletcher and Rossing, "The Physics of Musical Instruments",
/// 2nd ed., ch. 12. The default decay times and damper cutoff are voicing starting points, not
/// measurements of any one piano.
namespace pianolab::models {

/// The most modes a string can have: the upper bound of `StringConfig::detail`.
inline constexpr std::size_t maxModes = 64;

/// How many modes are rendered side by side: independent work the CPU can overlap. A string's
/// modes are rendered in groups this size, the last padded with silent modes.
inline constexpr std::size_t modeLanes = 4;
static_assert(maxModes % modeLanes == 0);

/// Settings shared by every string. The defaults are the built-in settings.
struct StringConfig {
    /// Peak amplitude at full velocity, as the strike starts the partials in step. A stiff
    /// string's partials then drift out of step, so its peak wanders around this, up to about a
    /// third above it at the top of the keyboard. Kept well below 1.0 so several keys can sound
    /// together.
    double gain = 0.25;
    /// How fast a strike reaches its level: the time to close 60 dB of the gap, in seconds.
    /// Short enough to sound instant, long enough to avoid a click.
    double attackT60 = 0.005;
    /// How long a held note takes to fall by 60 dB, in seconds, along the keyboard (see
    /// `engine_core::Curve`).
    engine_core::Curve decayT60{{engine_core::lowestNote, 30.0}, {engine_core::highestNote, 1.0}};
    /// How long a note takes to fall by 60 dB once the damper is on it (the key is released),
    /// in seconds. A string that dies faster by itself keeps its own pace.
    double releaseT60 = 0.25;
    /// How fast the high partials die, beyond the string's own decay: the T60 a partial at 10 kHz
    /// would have from the loss that grows with frequency alone, in seconds. That loss grows with
    /// the square of the frequency, so a partial at 5 kHz gets a quarter of it; the fundamental
    /// keeps the string's own decay (`decayT60`).
    double partialLossT60 = 0.35;
    /// The MIDI note of the highest key with a damper. Keys above it ring out by themselves when
    /// released, as on a grand. 90 is F#6; 108 (C8) damps every key.
    std::size_t highestDamper = 90;
    /// How many modes (partials) each string has, at most: the main lever between quality and
    /// cost. Partials at or above the Nyquist frequency are always left out, so the top keys
    /// have fewer.
    std::size_t detail = maxModes;
    /// Below this amplitude a released key counts as silent and stops being rendered.
    /// 1e-5 is -100 dB.
    double silenceThreshold = 1e-5;
    /// How stiff the strings are, as a scale on every key's inharmonicity coefficient B: 1 is the
    /// strings' own, as designed, and 0 a perfectly flexible string whose partials are harmonic.
    double inharmonicity = 1.0;
    /// Each key's speaking length, in millimetres, along the keyboard. The built-in strings are
    /// the concert grand's (see `string_scales.hpp`).
    engine_core::Curve length = lengthCurve(concertGrandScale);
    /// Each key's steel core (the whole wire on a plain string): its diameter in millimetres.
    engine_core::Curve coreDiameter = coreCurve(concertGrandScale);
    /// How many keys from A0 up have copper-wound strings.
    std::size_t woundStrings = concertGrandScale.woundStrings;
    /// The copper winding wire's diameter on the wound strings, in millimetres. Keys above the
    /// wound ones are plain, whatever this says there.
    engine_core::Curve windingDiameter = windingCurve(concertGrandScale);
    /// The core's Young's modulus, in gigapascals: how stiff its steel is.
    engine_core::Curve youngsModulus{{engine_core::lowestNote, 202.0}};
};

/// Every `StringConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple stringConfigFields{
    engine_core::Field<StringConfig, double>{
        .name = "gain",
        .member = &StringConfig::gain,
        .min = 0.0,
        .max = 1.0,
        .unit = "",
        .description = "Peak amplitude of one key at full velocity",
    },
    engine_core::Field<StringConfig, double>{
        .name = "attackT60",
        .member = &StringConfig::attackT60,
        .min = 0.0005,
        .max = 1.0,
        .unit = "s",
        .description = "Time for a strike to settle within 60 dB of its level",
    },
    engine_core::CurveField<StringConfig>{
        .name = "decayT60",
        .member = &StringConfig::decayT60,
        .min = 0.05,
        .max = 120.0,
        .unit = "s",
        .description = "Time for a held note to fall by 60 dB, along the keyboard",
        .replacesLow = "decayT60Low",
        .replacesHigh = "decayT60High",
    },
    engine_core::Field<StringConfig, double>{
        .name = "releaseT60",
        .member = &StringConfig::releaseT60,
        .min = 0.01,
        .max = 30.0,
        .unit = "s",
        .description = "Time for the sound to fall by 60 dB once the damper is on the string",
    },
    engine_core::Field<StringConfig, double>{
        .name = "partialLossT60",
        .member = &StringConfig::partialLossT60,
        .min = 0.01,
        .max = 1000.0,
        .unit = "s",
        .description = "How fast high partials die: a 10 kHz partial's T60 from that loss alone",
    },
    engine_core::Field<StringConfig, std::size_t>{
        .name = "highestDamper",
        .member = &StringConfig::highestDamper,
        .min = 21,
        .max = 108,
        .unit = "",
        .description = "MIDI note of the highest key with a damper (90 is F#6, 108 damps all)",
    },
    engine_core::Field<StringConfig, std::size_t>{
        .name = "detail",
        .member = &StringConfig::detail,
        .min = 1,
        .max = maxModes,
        .unit = "modes",
        .description = "How many partials each string has at most: more is richer and costs more",
    },
    engine_core::Field<StringConfig, double>{
        .name = "silenceThreshold",
        .member = &StringConfig::silenceThreshold,
        .min = 1e-9,
        .max = 1e-2,
        .unit = "",
        .description = "Amplitude below which a released key stops being rendered",
    },
    engine_core::Field<StringConfig, double>{
        .name = "inharmonicity",
        .member = &StringConfig::inharmonicity,
        .min = 0.0,
        .max = 4.0,
        .unit = "",
        .description = "How stiff the strings are: 1 is as designed, 0 harmonic partials",
    },
    engine_core::CurveField<StringConfig>{
        .name = "length",
        .member = &StringConfig::length,
        .min = 10.0,
        .max = 10'000.0,
        .unit = "mm",
        .description = "Speaking length of each key's string",
        .replacesLow = {},
        .replacesHigh = {},
    },
    engine_core::CurveField<StringConfig>{
        .name = "coreDiameter",
        .member = &StringConfig::coreDiameter,
        .min = 0.1,
        .max = 10.0,
        .unit = "mm",
        .description = "Diameter of each string's steel core (the whole wire on a plain string)",
        .replacesLow = {},
        .replacesHigh = {},
    },
    engine_core::Field<StringConfig, std::size_t>{
        .name = "woundStrings",
        .member = &StringConfig::woundStrings,
        .min = 0,
        .max = engine_core::keyCount,
        .unit = "keys",
        .description = "How many keys from A0 up have copper-wound strings",
    },
    engine_core::CurveField<StringConfig>{
        .name = "windingDiameter",
        .member = &StringConfig::windingDiameter,
        .min = 0.05,
        .max = 10.0,
        .unit = "mm",
        .description = "Diameter of the copper winding wire on the wound strings",
        .replacesLow = {},
        .replacesHigh = {},
    },
    engine_core::CurveField<StringConfig>{
        .name = "youngsModulus",
        .member = &StringConfig::youngsModulus,
        .min = 1.0,
        .max = 1000.0,
        .unit = "GPa",
        .description = "Young's modulus of each string's core: how stiff its steel is",
        .replacesLow = {},
        .replacesHigh = {},
    },
};

/// The strings' materials: piano wire (the steel core), as Chabassier and Duruflé give it, and
/// the copper winding. Densities in kg/m^3.
inline constexpr double steelDensity = 7850.0;
inline constexpr double copperDensity = 8920.0;

/// The largest inharmonicity coefficient a string's design gives, before the `inharmonicity`
/// scale: a string so stiff for its tension that half the force holding its pitch is its own
/// stiffness. Real strings stay below 0.03; this only keeps odd designs safe.
inline constexpr double maxStringInharmonicity = 1.0;

/// Validates a string configuration. Always returns a usable one: out-of-range values are
/// replaced with the built-in defaults, each reported as an `Error` prefixed with `prefix`.
[[nodiscard]] engine_core::Validated<StringConfig> validate(const StringConfig& config,
                                                            std::string_view prefix = "");

/// One mode's fixed values: how far it turns each sample, and how loud it is.
///
/// Single precision, like the mode's state, so the CPU turns twice as many modes at once. It's
/// plenty: the phase step's rounding moves a pitch by well under a thousandth of a cent, and the
/// slow drift off its circle is put right every `chunkSize` samples.
struct ModeCoeffs {
    float cosStep = 1.0F; ///< cos of the phase step per sample
    float sinStep = 0.0F; ///< sin of the phase step per sample
    float weight = 0.0F;  ///< its share of the string's level; 0 for a padding mode
    /// How much faster than the string's level it decays, as a factor per sample: 1 for the
    /// fundamental, less for higher partials. While the key is held, and once it's released.
    float heldDecay = 1.0F;
    float releasedDecay = 1.0F;
    /// The same factors over `chunkSize` samples.
    float heldChunkDecay = 1.0F;
    float releasedChunkDecay = 1.0F;
};

/// Values derived once from the configuration, the key and the sample rate.
struct StringCoeffs {
    std::array<ModeCoeffs, maxModes> modes{};
    std::size_t modeCount = 0; ///< the modes that sound; 0 if even the fundamental can't
    /// The modes rendered: `modeCount` rounded up to a whole number of `modeLanes` groups.
    std::size_t renderedModes = 0;
    double gain = 0.0;
    double attackCoeff = 0.0;  ///< per-sample glide toward the struck level
    double heldRate = 1.0;     ///< per-sample level factor while the key is held
    double releasedRate = 1.0; ///< per-sample level factor once the key is released
    /// True when releasing the key changes how fast some mode decays beyond the string's level.
    bool releaseChangesDecay = false;
    double silenceThreshold = 0.0;
};

/// A mode's running state: where it is in its cycle, as a point on a circle whose radius is how
/// far the mode has decayed beyond the string's level (1 just after a strike).
struct ModeState {
    float cos = 1.0F;
    float sin = 0.0F;    ///< the mode's waveform; starts at 0, so a strike doesn't jump
    float radius = 1.0F; ///< the radius the point should be at, put right every `chunkSize`
    /// While it grows back after a re-strike (see `strike`): its growth factor per sample.
    float growth = 1.0F;
    /// How loud it sounds: its weight from the last strike. Hammer and detail settings shape the
    /// strike, so a change to them is heard from the next one, never mid-note.
    float weight = 0.0F;
};

/// The running state. The level is double precision, for accuracy over long notes; the modes are
/// single (see `ModeCoeffs`).
struct StringState {
    std::array<ModeState, maxModes> modes{};
    /// The modes rendered: those the last strike set sounding, rounded up to whole groups.
    std::size_t soundingModes = 0;
    double level = 0.0;    ///< the level the string rings at, decaying every sample
    double envelope = 0.0; ///< the level heard, gliding toward `level` (the attack)
    /// Samples rendered since the modes were last put back on their circles (see `renderAdd`).
    std::size_t sinceTrued = 0;
    /// How many more `chunkSize` boundaries the modes keep growing back after a strike.
    std::size_t growing = 0;
    /// True when something changed the modes' decay partway between two boundaries (a release,
    /// new settings): the next boundary takes their radii as they are, instead of putting them
    /// right.
    bool decayChanged = false;
    bool released = true;
};

/// How many samples the string renders between putting its modes back on their circles, and the
/// most it sums at once.
inline constexpr std::size_t chunkSize = 64;

/// How many `chunkSize` boundaries a re-struck mode takes to grow back to full size: about 5 ms,
/// like the attack, so a re-strike brightens the note again without a click.
inline constexpr std::size_t regrowthChunks = 4;

/// One key's string: its fixed coefficients and its running state.
struct StringKey {
    StringCoeffs coeffs;
    StringState state;
};

/// The per-sample smoothing coefficient that closes 60 dB of the gap to a target in
/// `t60Seconds`, at `sampleRate` samples per second.
[[nodiscard]] double t60Coeff(double t60Seconds, double sampleRate) noexcept;

/// The held-note T60 of MIDI `note`, from the `decayT60` curve.
[[nodiscard]] double decayT60(const StringConfig& config, int note) noexcept;

/// The weight per metre of MIDI `note`'s string, in kg/m: its steel core, and its copper
/// winding if it's wound. Close-wound round wire weighs pi/4 of a solid tube its size:
/// rho pi^2 w (d + w) / 4 a metre, for winding wire w on core d.
[[nodiscard]] double linearDensity(const StringConfig& config, int note) noexcept;

/// The tension, in newtons, that brings MIDI `note`'s string to sound its first partial at
/// `pitch` hertz: T = 4 mu (L f0)^2, where f0 = pitch / sqrt(1 + B) is its flexible-string
/// fundamental (B before the `inharmonicity` scale, which voices the sound, not the string).
[[nodiscard]] double tension(const StringConfig& config, int note, double pitch) noexcept;

/// The inharmonicity coefficient B of MIDI `note`'s string tuned to `pitch` hertz, times
/// `inharmonicity`: pi^3 E d^4 / (64 T L^2) on its core (Fletcher 1964), at most
/// `maxStringInharmonicity` before the scale.
[[nodiscard]] double inharmonicity(const StringConfig& config, int note, double pitch) noexcept;

/// How many times the key's pitch (its first partial) partial `number` sounds at, on a string of
/// inharmonicity `b`: number sqrt((1 + b number^2) / (1 + b)). Exactly `number` when b is 0.
[[nodiscard]] double partialRatio(int number, double b) noexcept;

/// How many partials a string sounding at `frequency` hertz, of inharmonicity `b`, has at
/// `sampleRate`: up to `detail`, and only those below the Nyquist frequency.
[[nodiscard]] std::size_t partialCount(std::size_t detail, double frequency, double b,
                                       double sampleRate) noexcept;

/// A silent string for MIDI `note`, sounding at `frequency` hertz, struck by `hammer`,
/// prepared for `sampleRate`. Its partials are scaled together so that, struck at full
/// velocity, the string peaks at `gain` whatever its detail.
[[nodiscard]] StringKey makeStringKey(int note, double frequency,
                                      const engine_core::Valid<StringConfig>& config,
                                      const engine_core::Valid<HammerConfig>& hammer,
                                      double sampleRate) noexcept;

/// The key is pressed: the string's level jumps to the one for this velocity, and the sound
/// glides there quickly. Each mode's phase carries on, so re-striking a ringing string changes
/// its level smoothly instead of clicking. The strike sets each partial's weight from the
/// current settings; a partial that wasn't sounding starts from zero.
[[nodiscard]] StringKey strike(StringKey key, float velocity) noexcept;

/// The key is released: the damper comes down (if the key has one) and the sound dies faster.
[[nodiscard]] StringKey release(StringKey key) noexcept;

/// The damper leaves the string without striking it (the sustain pedal goes down): a string still
/// ringing goes back to decaying as if its key were held.
[[nodiscard]] StringKey lift(StringKey key) noexcept;

/// Adds the string's sound into `out` and returns its new state.
[[nodiscard]] StringKey renderAdd(StringKey key, std::span<float> out) noexcept;

/// `live` with the settings of `fresh` (the same key, built from new settings), keeping its
/// sound: each mode's phase and the level carry on, so a ringing string changes pitch or decay
/// without a click. Gain, hammer and detail changes are heard from the next strike: they shape
/// the strike, and changing a ringing partial's weight would make it jump.
[[nodiscard]] StringKey adopt(StringKey live, const StringKey& fresh) noexcept;

/// True when the key has died away below its silence threshold, whether held or released.
[[nodiscard]] bool isSilent(const StringKey& key) noexcept;

} // namespace pianolab::models
