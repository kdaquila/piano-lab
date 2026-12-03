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
/// frequency, so nothing aliases.
///
/// **The strike** is worked out live, against the moving string (see `hammer.hpp` for the
/// hammer). While the hammer touches the string, each sample the felt's force comes from how far
/// it's squashed: the hammer's position less the string's at the strike point, the sum of the
/// modes' displacements there. The force pushes each mode as its shape at the strike point allows,
/// and slows the hammer, until the hammer bounces off. Each mode is a resonator whose response to
/// a push is exact (Bank, Zambon and Fontana 2010), and the felt's force is updated several times a
/// sample where it's stiff enough to need it (`HammerCoeffs::substeps`), so the strike is stable
/// at any sample rate. A ringing string struck again meets the hammer as it's moving, as a real
/// one does.
///
/// **What's heard** is the force the string puts on the bridge, its tension times its slope
/// there, at the far end from the hammer: mode n gives it in proportion to n times its
/// displacement, with alternate modes' signs flipped. So partial n's level is its
/// shape at the strike point times the felt force's spectrum at its frequency, which makes a
/// faster hammer, with its shorter, harder contact, brighter. Each key is scaled so the fastest
/// hammer makes it peak at `gain`, the strike included: at the top keys the push the bridge
/// feels while the hammer touches is the peak, and the ringing is quieter.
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
    /// Peak amplitude of a key struck by the fastest hammer, from the strike to a little after the
    /// hammer leaves. Kept well below 1.0 so several keys can sound together.
    double gain = 0.25;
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

/// One mode's fixed values for rendering: how far it turns each sample, how fast it decays and
/// how loud it is.
///
/// Single precision, like the mode's state, so the CPU turns twice as many modes at once. It's
/// plenty: the phase step's rounding moves a pitch by well under a thousandth of a cent, and the
/// slow drift off its circle is put right every `chunkSize` samples.
struct ModeCoeffs {
    float cosStep = 1.0F; ///< cos of the phase step per sample
    float sinStep = 0.0F; ///< sin of the phase step per sample
    /// How much it gives the sound per metre of displacement (the bridge force it makes, scaled
    /// to the key's gain); 0 for a padding mode.
    float weight = 0.0F;
    /// How much it decays, as a factor per sample: while the key is held, and once it's released.
    float heldDecay = 1.0F;
    float releasedDecay = 1.0F;
    /// The same factors over `chunkSize` samples.
    float heldChunkDecay = 1.0F;
    float releasedChunkDecay = 1.0F;
};

/// One mode's fixed values for the strike, in double precision: the felt's force is the
/// difference of two nearly equal positions.
struct StrikeModeCoeffs {
    double shape = 0.0; ///< its shape at the strike point, sin(n pi b)
    /// How far one newton-second of the hammer's push moves it, in metres: 2 shape / (mu L omega).
    double push = 0.0;
    double cosStep = 1.0; ///< its turn over one substep, decay included
    double sinStep = 0.0;
};

/// The key's hammer, ready to strike.
struct HammerCoeffs {
    double mass = 1.0;      ///< kg
    double stiffness = 0.0; ///< the felt's K, in N/m^p
    double exponent = 1.0;  ///< the felt's p
    /// How many times a sample the felt's force is worked out while the hammer touches the string:
    /// enough that the stiffest contact the fastest hammer makes stays stable.
    std::size_t substeps = 1;
    double step = 0.0; ///< a substep, in seconds
    /// The longest the hammer is followed after a strike, in samples, even if it hasn't left.
    std::size_t maxSamples = 0;
    /// How the key's velocity becomes the hammer's speed.
    TouchConfig touch;
};

/// Values derived once from the configuration, the key and the sample rate.
struct StringCoeffs {
    std::array<ModeCoeffs, maxModes> modes{};
    std::array<StrikeModeCoeffs, maxModes> strikeModes{};
    HammerCoeffs hammer;
    std::size_t modeCount = 0; ///< the modes that sound; 0 if even the fundamental can't
    /// The modes rendered: `modeCount` rounded up to a whole number of `modeLanes` groups.
    std::size_t renderedModes = 0;
    /// True when releasing the key changes how fast some mode decays.
    bool releaseChangesDecay = false;
    double silenceThreshold = 0.0;
};

/// A mode's running state: its displacement, in metres, as the imaginary part of a point turning
/// on a circle whose radius is the mode's size.
struct ModeState {
    float cos = 0.0F;
    float sin = 0.0F;    ///< the mode's displacement; it starts at 0, so a strike doesn't jump
    float radius = 0.0F; ///< the radius the point should be at, put right every `chunkSize`
    /// How loud it sounds: its weight from the last strike. Settings that change it are heard
    /// from the next strike, never mid-note.
    float weight = 0.0F;
};

/// The hammer, from the strike until it has left the string.
struct HammerState {
    double position = 0.0;   ///< m, in the direction it strikes
    double speed = 0.0;      ///< m/s
    double force = 0.0;      ///< the felt's, in newtons, as of the last substep
    std::size_t samples = 0; ///< since the strike
    bool flying = false;     ///< true until it has bounced off
};

/// The running state. The modes are single precision (see `ModeCoeffs`), except while the
/// hammer touches the string.
struct StringState {
    std::array<ModeState, maxModes> modes{};
    /// The modes rendered: those the last strike set sounding, rounded up to whole groups.
    std::size_t soundingModes = 0;
    HammerState hammer;
    /// The most the string can sound at: the sum of its modes' sizes times their weights, as of
    /// the last time the modes were put right or the hammer left.
    double loudness = 0.0;
    /// Samples rendered since the modes were last put back on their circles (see `renderAdd`).
    std::size_t sinceTrued = 0;
    /// True when something changed the modes' size or decay partway between two boundaries (the
    /// hammer, a release, new settings): the next boundary takes their radii as they are, instead
    /// of putting them right.
    bool decayChanged = false;
    bool released = true;
};

/// How many samples the string renders between putting its modes back on their circles, and the
/// most it sums at once.
inline constexpr std::size_t chunkSize = 64;

/// One key's string: its fixed coefficients and its running state.
struct StringKey {
    StringCoeffs coeffs;
    StringState state;
};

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

/// A silent string for MIDI `note`, sounding at `frequency` hertz, struck by `hammer` at the
/// speeds `touch` gives, prepared for `sampleRate`. It's scaled so the fastest hammer the touch
/// throws makes it peak at `gain`, whatever its detail.
[[nodiscard]] StringKey makeStringKey(int note, double frequency,
                                      const engine_core::Valid<StringConfig>& config,
                                      const engine_core::Valid<HammerConfig>& hammer,
                                      const engine_core::Valid<TouchConfig>& touch,
                                      double sampleRate) noexcept;

/// The key is pressed: its hammer flies at the string at the speed `velocity` (0-1) gives it
/// through the key's touch,
/// starting just where the string is, so the felt meets it from the next sample on, however it's
/// moving. The strike sets each partial's weight from the current settings; a partial that
/// wasn't sounding starts from rest.
[[nodiscard]] StringKey strike(StringKey key, float velocity) noexcept;

/// The key is released: the damper comes down (if the key has one) and the sound dies faster.
[[nodiscard]] StringKey release(StringKey key) noexcept;

/// The damper leaves the string without striking it (the sustain pedal goes down): a string still
/// ringing goes back to decaying as if its key were held.
[[nodiscard]] StringKey lift(StringKey key) noexcept;

/// Adds the string's sound into `out` and returns its new state.
[[nodiscard]] StringKey renderAdd(StringKey key, std::span<float> out) noexcept;

/// `live` with the settings of `fresh` (the same key, built from new settings), keeping its
/// sound: each mode's displacement carries on, so a ringing string changes pitch or decay
/// without a click. Gain, hammer and detail changes are heard from the next strike: they shape
/// the strike, and changing a ringing partial's weight would make it jump. (A hammer still on the
/// string meets the new felt at once; that moves the string, not its sound, so nothing jumps.)
[[nodiscard]] StringKey adopt(StringKey live, const StringKey& fresh) noexcept;

/// True when the key has died away below its silence threshold, whether held or released, and
/// its hammer has left the string.
[[nodiscard]] bool isSilent(const StringKey& key) noexcept;

} // namespace pianolab::models
