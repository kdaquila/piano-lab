#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/key_hearing.hpp>
#include <pianolab/models/string_scales.hpp>

#include <array>
#include <cstddef>
#include <limits>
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
/// **What the string gives** is the force it puts on the bridge, in newtons: its tension times
/// its slope there, at the far end from the hammer, so mode n gives it in proportion to n times its
/// displacement, with alternate modes' signs flipped. So partial n's force is its shape at the
/// strike point times the felt force's spectrum at its frequency, which makes a faster hammer, with
/// its shorter, harder contact, brighter. While the hammer touches the string, its every partial
/// pushes on the bridge at once, a short, hard shove: the strike's knock, once the board carries it
/// (step 6.5). The force goes to the board (`renderAdd`'s `out.body`), whose modes ring with
/// what reaches them and carry it to the ears (`BoardSound`): the strike's shove, whose weight is
/// low, rings them as the knock. A partial above the board's modes, where the board is
/// statistical, is heard directly as well, at each ear as the board's give and spread say
/// (`heardDirectly`, `out.heard`). Nothing scales a key: how loud each is comes from its
/// strings, its hammer and the board.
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
/// **Each mode decays by what it loses** (see `decayRate`): to the bridge, which gives a little
/// under the string as the soundboard gives there at the mode's frequency (key_bridge.hpp, step
/// 6.4), and inside the string and to the air, from its design. Nothing about it is a setting. A
/// heavy, short string loses most to the bridge, so the top keys die fastest; the steel's own
/// losses grow with frequency, so high partials die before low ones. A partial near one of the
/// board's modes loses more, and its pitch moves a little: the board is springy under a partial
/// below its mode and heavy above it. The tuner sets each key's strings so their struck unison
/// sounds at its pitch on the board (`tunedOnBoard`).
///
/// Sources: the modal approach (a string as a sum of exponentially decaying partials) follows
/// Bank, Zambon and Fontana, "A modal-based real-time piano synthesizer", IEEE Trans. Audio,
/// Speech and Language Processing 18(4), 2010. Undamped top strings follow Fletcher and Rossing,
/// "The Physics of Musical Instruments", 2nd ed., ch. 12. The damper's decay and cutoff are
/// voicing starting points, not measurements of any one piano.
namespace pianolab::models {

/// The most modes a string can have: the upper bound of `StringConfig::detail`.
inline constexpr std::size_t maxModes = 64;

/// The most modes a key renders: each partial of each of its strings, as the unison's own modes
/// (see `UnisonModeCoeffs`).
inline constexpr std::size_t maxKeyModes = maxModes * maxStrings;

/// How many modes are rendered side by side: a whole vector of the widest the engine may use
/// (AVX2's 8 floats). A key's modes are rendered in groups this size, the last padded with
/// silent modes.
inline constexpr std::size_t modeLanes = 8;
static_assert(maxKeyModes % modeLanes == 0);

/// The most longitudinal modes a key has. A low bass string's first sits near 20 times its pitch,
/// and the modes the transverse partials' sums reach go no higher than twice the top partial, so
/// 16 covers a bass string with every partial.
inline constexpr std::size_t maxLongModes = 16;

/// How much of the longitudinal pull on the bridge is heard, relative to the transverse push: the
/// soundboard answers a pull along the string less than a push across it. Bank found a constant
/// 0.2 to 0.5 sounds right against a soundboard measured for transverse pushes ("Physics-based
/// sound synthesis of string instruments including geometric nonlinearities", PhD thesis,
/// Budapest University of Technology and Economics, 2006, section 6.3.4); milestone 6's soundboard
/// takes the two forces itself and replaces this stand-in.
inline constexpr double longitudinalCoupling = 0.35;

/// Below this share of the string's own loudness, the longitudinal modes' sound isn't heard: 60 dB
/// down, under the partials beside it (the phantoms sit among them) by more than masking needs.
/// Once a strike's longitudinal sound has fallen below it, they stop being driven until the next
/// strike: the stretch only fades, and it fades faster than the string, so it can't come back.
/// That saves their cost on all but loud playing, and on the treble, whose longitudinal modes sit
/// high above its partials, soon after the strike even then.
inline constexpr double audibleStretch = 1e-3;

/// Settings shared by every string. The defaults are the built-in settings.
struct StringConfig {
    /// The whole piano's level (the volume): what a sample of 1 is, as a fraction of
    /// `fullScalePressure` at the player's ears. At 1 the loudest key played alone just reaches
    /// full scale; above it, the live output's limiter (`engine_core::limit`) keeps the loudest
    /// strikes and chords inside it, so the notes can be played as loud as a room needs: a strike's
    /// peak stands 14 to 16 dB above its note. How loud each key is against the others comes from
    /// the physics; this only sets where it all sits. A change fades in at once (`BoardSound`).
    double gain = 1.0;
    /// How long a note takes to fall by 60 dB once the damper is on it (the key is released),
    /// in seconds. A string that dies faster by itself keeps its own pace.
    double releaseT60 = 0.25;
    /// The MIDI note of the highest key with a damper. Keys above it ring out by themselves when
    /// released, as on a grand. 90 is F#6; 108 (C8) damps every key.
    std::size_t highestDamper = 90;
    /// How many modes (partials) each string has, at most: the main lever between quality and
    /// cost. Partials at or above the Nyquist frequency are always left out, so the top keys
    /// have fewer. The hammer feels them all while it's on the string, so fewer than reach about
    /// 3.5 kHz change the strike too: the string gives less under it, the hammer stays on longer,
    /// and the key sounds louder as well as duller.
    std::size_t detail = maxModes;
    /// Below this level, as a sample, a key or the board counts as silent and stops being
    /// rendered. 1e-5 is -100 dB.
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
    /// How many strings each key has, along the keyboard: 1, 2 or 3, its points whole numbers.
    /// Between points far apart the curve passes through fractions, which round to the nearest
    /// count; points on neighbouring keys make a clean step, as a scale's stringing does.
    engine_core::Curve strings = stringsCurve(concertGrandScale);
    /// How far apart each key's strings are tuned, in cents, along the keyboard: d between
    /// neighbours, so a trichord's sit at -d, 0 and +d and a bichord's at -d/2 and +d/2 from the
    /// key's pitch. The built-in 1.2 cents, at every key, is the owner's choice (step 7.5): the
    /// references' decays fit it far better than the 0.5 the owner first chose by ear, when at 1
    /// cent, with every key detuned alike, a chord's beats swept like a synthesizer. It puts a
    /// trichord's outer strings 2.4 cents apart, within what listeners preferred of a concert
    /// grand's trichords tuned 0 to 3 cents apart (Kirk, "Tuning preferences for piano unison
    /// groups", JASA 31(12), 1959); expertly tuned grands measure about 1.5 cents between strings
    /// (Campbell, Physics Today, April 2014). No source at hand measures it along the keyboard.
    /// Honky-tonk is about 5 to 10.
    engine_core::Curve unisonDetune{{engine_core::lowestNote, 1.2}};
};

/// Every `StringConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple stringConfigFields{
    engine_core::Field<StringConfig, double>{
        .name = "gain",
        .member = &StringConfig::gain,
        .min = 0.001,
        .max = 10.0,
        .unit = "",
        .description = "The whole piano's level",
    },
    engine_core::Field<StringConfig, double>{
        .name = "releaseT60",
        .member = &StringConfig::releaseT60,
        .min = 0.01,
        .max = 30.0,
        .unit = "s",
        .description = "Time for the sound to fall by 60 dB once the damper is on the string",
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
        .description = "Level below which a key or the board stops being rendered",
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
        .integer = false,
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
        .integer = false,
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
        .integer = false,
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
        .integer = false,
    },
    engine_core::CurveField<StringConfig>{
        .name = "strings",
        .member = &StringConfig::strings,
        .min = 1.0,
        .max = static_cast<double>(maxStrings),
        .unit = "strings",
        .description = "How many strings each key has: 1, 2 or 3",
        .replacesLow = {},
        .replacesHigh = {},
        .integer = true,
    },
    engine_core::CurveField<StringConfig>{
        .name = "unisonDetune",
        .member = &StringConfig::unisonDetune,
        .min = 0.01,
        .max = 50.0,
        .unit = "cents",
        .description = "How far apart each key's strings are tuned, between neighbours",
        .replacesLow = {},
        .replacesHigh = {},
        .integer = false,
    },
};

/// The strings' materials: piano wire (the steel core), as Chabassier and Duruflé give it, and
/// the copper winding. Densities in kg/m^3.
inline constexpr double steelDensity = 7850.0;
inline constexpr double copperDensity = 8920.0;

/// The air's viscosity (kg/(m s)), as Issanchou et al. take it for a string's air drag, with its
/// density (`airDensity`, key_hearing.hpp).
inline constexpr double airViscosity = 1.8e-5;

/// The steel's viscoelastic loss angle in Valette and Cuesta's model, as Issanchou et al. fitted
/// it to a steel string (JSV 393, 2017, section 4.2). Copper windings rub more, by an amount no
/// source at hand gives, so wound strings get the steel's.
///
/// Issanchou et al. also fitted a constant thermoelastic 1/Q of 2.03e-4, on a 0.43 mm electric
/// guitar string. Piano strings don't follow it: at 3 kHz it alone takes 17 dB/s, more than the
/// 14 to 16 dB/s that the reference pianos' partials lose there in all (step 7.3). Zener's
/// thermoelasticity of the bent wire (`steelDiffusivity`) takes its place.
inline constexpr double viscoelasticLossAngle = 4.5e-3;

/// Piano wire's thermoelasticity, after Zener: a bent wire's stretched side cools and its
/// squeezed side warms, and the heat flowing across it takes 1/Q = strength w t / (1 + (w t)^2)
/// of the bending's share of the energy, with t = d^2 / (13.55 D) for a round wire of diameter d
/// (its first thermal mode across, where J1' = 0 at 1.841 times the radius). The strength is
/// E alpha^2 T / (rho c), with high-carbon steel's expansion alpha = 1.2e-5 /K, heat capacity
/// c = 460 J/(kg K) and room temperature T = 293 K; its diffusivity D, from a thermal
/// conductivity of 45 W/(m K), is 1.25e-5 m^2/s. The peak, near 30 Hz for a 1 mm core, sits far
/// below the partials, so the heat is a small loss on a piano string.
inline constexpr double steelExpansion = 1.2e-5;
inline constexpr double steelHeatCapacity = 460.0;
inline constexpr double roomTemperature = 293.0;
inline constexpr double steelDiffusivity = 1.25e-5;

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
    /// The force on the bridge it makes per metre of displacement, in newtons; 0 for a padding
    /// mode.
    float weight = 0.0F;
    /// How much it decays, as a factor per sample: while the key is held, and once it's released.
    float heldDecay = 1.0F;
    float releasedDecay = 1.0F;
    /// The same factors over `chunkSize` samples.
    float heldChunkDecay = 1.0F;
    float releasedChunkDecay = 1.0F;
    /// How much further it turns each sample per unit of the string's stretch (see
    /// `StringState::stretch`): its turn over 2 (1 + B n^2), as a tension raised by a fraction s
    /// raises the frequency of mode n by s / (2 (1 + B n^2)) of itself, bending's share of its
    /// stiffness staying put.
    float glide = 0.0F;
    /// The most it may turn further, as `glide` times the stretch: for a mode above a quarter of
    /// the sample rate, what keeps it below the Nyquist frequency, tan(pi - turn) (the glide turns
    /// by its arctangent); unbounded below. A piano's strings stay far inside it; a short, thick
    /// bar a hammer stretches by far more than steel could take would otherwise glide past it.
    float maxGlide = std::numeric_limits<float>::max();
    /// What's heard of it directly at each ear, in pascals per newton of its force: 0 below the
    /// board's cutoff, where only the board's modes carry it (see `heardDirectly`).
    float left = 0.0F;
    float right = 0.0F;
};

/// One of the string's longitudinal modes, ready to render (see `StringKey`'s notes on the
/// stretch). It's a resonator driven by the products of the transverse modes' displacements,
/// turning by `poleRe` + i `poleIm` each sample (its decay included).
struct LongModeCoeffs {
    float poleRe = 0.0F;
    float poleIm = 0.0F;
    /// Its share of the drive that only follows the drive, the part below its resonance that
    /// is the stretch's uniform tension, not the mode ringing: Im(1 / (1 - pole)) per unit of
    /// drive. It's taken out of what's heard, which keeps the bridge's steady pull out of the
    /// sound.
    float rest = 0.0F;
    /// The longitudinal force it puts on the bridge per unit of its state, in newtons.
    float weight = 0.0F;
    /// The pairs of transverse partials n and n + k (k this mode's number) that drive it, from n =
    /// `firstPair` to `lastPair`: none if `lastPair` is below `firstPair` (see `Longitudinal`).
    std::size_t firstPair = 1;
    std::size_t lastPair = 0;
    /// As a transverse mode's (`ModeCoeffs`): what's heard of it directly.
    float left = 0.0F;
    float right = 0.0F;
};

/// One partial's fixed values for the strike, in double precision: the felt's force is the
/// difference of two nearly equal positions. While the hammer touches them, a key's strings move
/// together, so this is the partial of their shared motion, the strings' average.
struct StrikeModeCoeffs {
    double shape = 0.0; ///< its shape at the strike point, sin(n pi b)
    /// How far one newton-second of the hammer's push moves it, in metres: 2 shape / (k mu L
    /// omega) on k strings, as each gets 1/k of the push.
    double push = 0.0;
    /// Its turn over one substep, decay included: at the strings' average frequency, losing what
    /// each loses itself and k times the bridge's share, as k strings moving together push on it.
    double cosStep = 1.0;
    double sinStep = 0.0;
};

/// One of a partial's unison modes: how much of the strings' shared motion it carries.
///
/// A key's strings all push on one bridge, and the bridge's motion pushes back on each, so each
/// partial's strings (at most `maxStrings`) are coupled, and move together as a few modes of
/// their own, each with its own frequency and decay (Weinreich, "Coupled piano strings", JASA
/// 62(6), 1977). Moving together, the strings push hard on the bridge and lose their energy fast;
/// moving against each other, they hardly push on it and ring on. Each mode is a point turning on
/// its own circle, like a single string's, and its displacement is its share of the strings'
/// average displacement, so the strings' average (what the hammer meets) and the bridge force
/// (what's heard) are the sums of the partial's modes. A hammer's push of the strings' average by
/// x moves each mode by `share` times x, a complex number: the shares of a partial's modes add
/// up to 1.
///
/// The hammer doesn't push the strings evenly (step 9.1, `strikeWeights`), so what it gives them
/// is shared out by `struckRe` and `struckIm` instead: each mode's share of a push split among the
/// strings as the hammer's is, which also add up to 1.
struct UnisonModeCoeffs {
    double shareRe = 0.0;  ///< its share's real part
    double shareIm = 0.0;  ///< and its imaginary part
    double struckRe = 0.0; ///< its share of the hammer's push, its real part
    double struckIm = 0.0; ///< and its imaginary part
};

/// The key's hammer, ready to strike.
struct HammerCoeffs {
    double mass = 1.0;      ///< kg
    double stiffness = 0.0; ///< the felt's K, in N/m^p
    double exponent = 1.0;  ///< the felt's p
    double loss = 0.0;      ///< the felt's tau, in seconds (see `HammerConfig::feltLoss`)
    /// How far the hammer and the strings at the strike point give to a push together: 1 / m plus
    /// the strings' modes' share, in 1/kg. The felt's loss is worked out against it.
    double give = 0.0;
    /// How many times a sample the felt's force is worked out while the hammer touches the string:
    /// enough that the stiffest contact the fastest hammer makes stays stable.
    std::size_t substeps = 1;
    double step = 0.0; ///< a substep, in seconds
    /// The longest the hammer is followed after a strike, in samples, even if it hasn't left.
    std::size_t maxSamples = 0;
    /// How the key's velocity becomes the hammer's speed.
    TouchConfig touch;
};

/// The longitudinal modes a strike sets sounding. Their drive comes from the partials it has, so
/// like the modes' weights they're taken at each strike: settings that change them are heard
/// from the next strike.
struct Longitudinal {
    std::array<LongModeCoeffs, maxLongModes> modes{}; ///< the first `count` are rendered
    std::size_t count = 0;
    /// The partials whose motion drives them: the first this many.
    std::size_t partials = 0;
};

/// How many floats the other keys' push on one partial over a stretch takes (see `SympathyCoeffs`).
inline constexpr std::size_t driveTerms = 6;

/// How the other keys' strings move this key's through the board (step 6.6, see `Sympathy`). The
/// far end of each string moves with the bridge, and that pushes partial n by T n pi / L times the
/// motion, the very coupling by which the partial pushes on the bridge, as reciprocity has it.
/// Each partial below `sympathyTop` takes it on its strings' shared motion, as it takes the
/// hammer's, and shares it out among its unison modes.
///
/// What it's handed for a stretch (`KeySound::drive`), `driveTerms` floats a partial, is the
/// push on the shared motion each sample, in its own turning from the stretch's start: three
/// complex terms, A + B t + C t^2, t the samples since the stretch began. So at sample t the push
/// is p^t (A + B t + C t^2), p the shared motion's pole. A chunk of it is taken, summed, at the
/// chunk's end, when the modes are put right.
struct SympathyCoeffs {
    /// The partials that take part: the first this many.
    std::size_t partials = 0;
    /// Each partial's shared motion's turn and decay over a sample: its strings moving together.
    std::array<float, maxModes> turn{};
    std::array<float, maxModes> decay{};
    /// The same over a chunk, as a turn: p^`chunkSize`, p its pole.
    std::array<float, maxModes> chunkRe{};
    std::array<float, maxModes> chunkIm{};
    /// A metre of the bridge's motion for a sample, as a push on the shared motion; 0 for a
    /// partial left out (`Unison::ringsWithBoard`).
    std::array<float, maxModes> push{};
    /// How hard a partial pushes on its bridge, in newtons, once it has answered a push of 1 a
    /// sample fully: whether a drive can make the key heard (`stirred`).
    std::array<float, maxModes> hold{};
    /// True when the key has a damper, which keeps the other strings from moving its own while
    /// it's down.
    bool damper = false;
};

/// Values derived once from the configuration, the key and the sample rate.
struct StringCoeffs {
    /// The key's modes: partial n's unison modes at n `strings` up to n `strings` + `strings` - 1.
    std::array<ModeCoeffs, maxKeyModes> modes{};
    /// Each mode's share of its partial's shared motion, laid out as `modes`.
    std::array<UnisonModeCoeffs, maxKeyModes> unisonModes{};
    /// Each partial's strike, against the strings' shared motion.
    std::array<StrikeModeCoeffs, maxModes> strikeModes{};
    HammerCoeffs hammer;
    std::size_t strings = 1;   ///< how many strings the key has, so modes each partial has
    std::size_t modeCount = 0; ///< the partials that sound; 0 if even the fundamental can't
    /// The modes rendered: `modeCount` times `strings`, rounded up to a whole number of
    /// `modeLanes` groups.
    std::size_t renderedModes = 0;
    /// True when releasing the key changes how fast some mode decays.
    bool releaseChangesDecay = false;
    double silenceThreshold = 0.0;
    /// The stretch per square metre of motion: E S pi^2 / (8 L^2 T), so the stretch is this times
    /// the sum of n^2 times partial n's size squared.
    double stretchPerSquare = 0.0;
    /// The string's longitudinal modes, as the next strike sets them sounding.
    Longitudinal longitudinal;
    /// How the board's motion moves it (step 6.6).
    SympathyCoeffs sympathy;
    /// The vector instructions its modes are turned with: the CPU's, not a setting.
    engine_core::VectorUnit vectorUnit = engine_core::VectorUnit::Plain;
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
    /// What's heard of it directly at each ear per metre of its displacement, from the last strike
    /// as its weight is: its weight times its heard gains (`ModeCoeffs::left` and `right`).
    /// One heard directly pushes on the board only while the hammer is on the strings (the
    /// knock); ringing freely, above the board's modes, what's heard of it directly is the board's
    /// answer to it, and its push on the modes below would count their faint part of that twice.
    float left = 0.0F;
    float right = 0.0F;
};

/// A longitudinal mode's running state.
struct LongModeState {
    float re = 0.0F;
    float im = 0.0F;
};

/// The hammer, from the strike until it has left the string.
struct HammerState {
    double position = 0.0;   ///< m, in the direction it strikes
    double speed = 0.0;      ///< m/s
    double force = 0.0;      ///< the felt's, in newtons, as of the last substep
    double squashed = 0.0;   ///< the felt's compression to the power p, as of the last substep
    std::size_t samples = 0; ///< since the strike
    bool flying = false;     ///< true until it has bounced off
};

/// The running state. The modes are single precision (see `ModeCoeffs`), except while the
/// hammer touches the string.
struct StringState {
    std::array<ModeState, maxKeyModes> modes{};
    /// The modes rendered: those the last strike set sounding, rounded up to whole groups.
    std::size_t soundingModes = 0;
    /// While the hammer touches the strings: each partial's shared motion, which the hammer
    /// pushes. The modes then hold only what's left of how the strings moved before the strike
    /// (the part in which they don't move together); the hammer's leaving shares the shared
    /// motion out among them again.
    std::array<ModeState, maxModes> shared{};
    std::size_t sharedCount = 0; ///< the partials in `shared`
    /// Each partial's shared motion as the hammer met it, before it pushed: when the hammer leaves,
    /// that part, turned on as the shared motion turns, goes back to the modes as it came from
    /// them, and only the rest, what the hammer gave, by its uneven shares (step 9.1).
    std::array<float, maxModes> metRe{};
    std::array<float, maxModes> metIm{};
    /// True when the modes held anything at the strike, so they ring on under the hammer.
    bool ringingUnderHammer = false;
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
    /// How far the string's swing stretches it: the extra tension its motion makes, averaged over
    /// a period, as a fraction of the tension it's tuned at. Worked out every `chunkSize` samples,
    /// it raises every mode's pitch (the glide).
    float stretch = 0.0F;
    /// True while the stretch drives the longitudinal modes audibly (see `audibleStretch`).
    bool stretching = false;
    /// The longitudinal modes' loudest sample since the modes were last put right.
    float longPeak = 0.0F;
    /// The longitudinal modes sounding, as of the last strike, and their states, each a point
    /// turning on a circle as a transverse mode's is, its displacement the imaginary part.
    Longitudinal longitudinal;
    std::array<LongModeState, maxLongModes> longModes{};
    /// True while a longitudinal mode still rings.
    bool longRinging = false;
    /// What the other keys have pushed on each partial's shared motion since the modes were last
    /// put right, carried on to the end of the last stretch (step 6.6), and whether any has.
    std::array<float, maxModes> movedRe{};
    std::array<float, maxModes> movedIm{};
    bool moving = false;
    /// True when the other keys pushed on the strings over the last chunk enough to make them
    /// heard (see `stirred`): while they do, a quiet string isn't silenced, so its answer can
    /// build up.
    bool stirred = false;
};

/// How many samples the string renders between putting its modes back on their circles, and the
/// most it sums at once.
inline constexpr std::size_t chunkSize = 64;

/// One key's string: its fixed coefficients and its running state.
struct StringKey {
    StringCoeffs coeffs;
    StringState state;
};

/// How fast partial `number` (1 the fundamental) of MIDI `note`'s string tuned to `pitch` hertz
/// decays while its key is held, in nepers per second: its amplitude falls as exp(-rate t), so its
/// T60 is ln(1000) / rate. It's the sum of what the mode loses:
/// - **to the bridge:** about T / L times the real part of the board's mobility Y at `bridge` at
///   the partial's frequency, T the tension and L the length. The mode pushes on the bridge with
///   T n pi / L times its size, which moves the bridge at that force times Y and does work on it;
///   over the mode's energy, mu L omega^2 / 4 times its size squared, that's 2 T Re(Y) / L for
///   the energy, half that for the amplitude. Y's imaginary part moves the partial's pitch
///   instead. Near one of the board's modes the string and the mode are solved together, as
///   `unison` solves them, and this is the string's mode alone there.
/// - **inside the string and to the air:** pi f / Q at the partial's frequency f, 1/Q the sum of
///   Valette and Cuesta's three losses ("Mécanique de la corde vibrante", 1993), as written by
///   Issanchou, Bilbao, Le Carrou, Touzé and Doaré (JSV 393, 2017, eq. 12):
///   - the air's drag, R / (2 pi mu f), R = 2 pi eta + 2 pi d sqrt(pi eta rho f), eta and rho the
///     air's viscosity and density and d the string's outside diameter, winding included;
///   - the steel's viscoelasticity, its loss angle delta times bending's share of the mode's
///     stiffness, E I k^2 / (T + E I k^2) with k = n pi / L, E I the core's bending stiffness:
///     B n^2 / (1 + B n^2) with the string's own B. On a real string B n^2 is small, and this is
///     Issanchou et al.'s 4 pi^2 mu E I delta f^2 / T^2, which grows with the frequency squared;
///     on a string so stiff it's a bar, it stays below delta, where theirs would grow without end;
///   - its thermoelasticity: the heat flowing across the bent wire, after Zener
///     (`steelDiffusivity`), a small loss at a piano's partials.
[[nodiscard]] double decayRate(const StringConfig& config, int note, double pitch, int number,
                               const KeyBridge& bridge) noexcept;

/// What a partial loses, taken apart (see `decayRate`), each in nepers per second.
struct Losses {
    double air = 0.0;    ///< to the air's drag
    double steel = 0.0;  ///< to the steel's viscoelasticity
    double heat = 0.0;   ///< to its thermoelasticity
    double bridge = 0.0; ///< to the bridge, and the board beneath it
    [[nodiscard]] double total() const noexcept { return air + steel + heat + bridge; }
};

/// `decayRate`'s losses for partial `number` of MIDI `note`'s string tuned to `pitch` hertz, one
/// by one; they add up to it.
[[nodiscard]] Losses lossesOf(const StringConfig& config, int note, double pitch, int number,
                              const KeyBridge& bridge) noexcept;

/// How many strings MIDI `note`'s key has: 1, 2 or 3, its `strings` curve there, rounded.
[[nodiscard]] std::size_t stringCount(const StringConfig& config, int note) noexcept;

/// Where each of MIDI `note`'s strings is tuned, in cents from the key's pitch: the first
/// `stringCount` of them; the rest 0 (step 9.1). A tuner never sets a unison's strings exactly
/// apart, so each is off in its own way: drawn once for the key from a fixed seed, evenly within
/// 1.5 times its `unisonDetune` of the pitch, which puts two of them `unisonDetune` apart on
/// average. Every render is the same, and each key has its own. A single string is at the pitch.
[[nodiscard]] std::array<double, maxStrings> unisonOffsets(const StringConfig& config,
                                                           int note) noexcept;

/// One unison mode of a partial (see `UnisonModeCoeffs`).
struct UnisonMode {
    double frequency = 0.0; ///< Hz
    double decayRate = 0.0; ///< nepers per second, as `decayRate`'s
    double shareRe = 1.0;   ///< its share of a push on the strings' average, as a complex number
    double shareIm = 0.0;   ///< its imaginary part
    /// Its share of a push split among the strings by the hammer's weights (see `unison`).
    double struckRe = 1.0;
    double struckIm = 0.0;
};

/// The unison modes of a partial: one a string, or fewer where strings are tuned alike (the
/// strings tuned alike then only ever move together).
struct Unison {
    std::array<UnisonMode, maxStrings> modes{}; ///< the first `count` are the partial's modes
    std::size_t count = 0;                      ///< how many modes the partial has
    /// The strings moving together, as the hammer meets them: their average frequency (Hz), and
    /// their decay (nepers per second) losing what each loses itself and the bridge's share once
    /// for each string.
    double sharedFrequency = 0.0;
    double sharedDecayRate = 0.0;
    /// True when the partial and the board's mode nearest it ring as one: their coupling splits
    /// them past the point where their decays would merge (see `unison`).
    bool ringsWithBoard = false;
};

/// The unison modes of partial `number` (1 the fundamental) of MIDI `note`'s strings, its key
/// tuned to `pitch` hertz.
///
/// Each string's partial alone would turn at its own frequency and lose what it loses inside the
/// string and to the air at its own rate. Together, each string's displacement x_i obeys
/// x_i' = (-a_i + i w_i) x_i - b (x_1 + ... + x_k), in each mode's complex amplitude, with b the
/// bridge's share, T / L times the board's mobility at `bridge` at the partial's frequency, a
/// complex number: the bridge moves with the sum of the strings' forces, and moves each string's
/// end with it (Weinreich 1977, whose bridge has a resistance and a reactance, as this one does).
/// The modes are that system's eigenvectors: a diagonal matrix less b times a matrix of ones,
/// whose eigenvalues solve 1 = b sum 1 / (d_i - lambda), d_i = -a_i + i w_i (Golub, "Some
/// modified matrix eigenvalue problems", SIAM Review 15(2), 1973).
///
/// b is the board's give at the partial's frequency, a small correction to the strings away from
/// the board's modes; on one, the strings and the mode ring as one, and the correction would have
/// them lose far more than the mode itself can take. So the board's mode the partial's give owes
/// most to (`resonance`) is solved with the strings: b becomes rest + g / (lambda - p), p the
/// mode's pole and g the strings' T / L times its residue, the rest of the board taken as it is
/// at the partial's frequency, and the eigenvalues are the roots of the polynomial that gives, one
/// more than there are strings. The one nearest the board's pole is mostly the board's; it isn't
/// rendered on its own, but folded into the strings' mode nearest it, their shares added and
/// their frequency and decay averaged by what each carries over its life (its share squared over
/// its decay). Far from the mode that changes nothing heard; on it, the pair of modes a hair apart
/// that would beat sounds as one, between them.
///
/// The strings and that mode ring as one (`ringsWithBoard`) when their coupling, sqrt(k g) for k
/// strings, is past half the gap between their decay rates: there the pair splits in two rather
/// than share one decay. Then the board's answer to it isn't a fixed gain, as sympathy takes it
/// (6.6, `Sympathy`): that partial is left out of it.
///
/// Where two of a partial's modes nearly coincide (an exceptional point, where the strings' detune
/// matches what the bridge takes), they nearly cancel each other, which single precision can't
/// render faithfully. There the strings' detune for that partial alone is moved by the least that
/// keeps every share's size below 8 times what it'd be alone, a percent or so of the detune:
/// hundredths of a cent.
///
/// The strings are tuned apart as `unisonOffsets` has them. Each mode's `struck` share is its
/// share of a push split among the strings by `weights` (averaging 1; all 1, the default, splits
/// it evenly), watched at their average: by Sherman and Morrison as for the even share, its share
/// times b sum w_i / (d_i - lambda), which is 1 for an even push.
[[nodiscard]] Unison unison(const StringConfig& config, int note, double pitch, int number,
                            const KeyBridge& bridge,
                            const std::array<double, maxStrings>& weights = evenStrike) noexcept;

/// The pitch MIDI `note`'s strings are tuned to so that, on `bridge`, their struck unison's first
/// partial (their shared motion, `Unison::sharedFrequency`) sounds at `pitch` hertz, as a tuner
/// tunes a piano with its board in place.
[[nodiscard]] double tunedOnBoard(const StringConfig& config, int note, double pitch,
                                  const KeyBridge& bridge) noexcept;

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

/// A silent string for MIDI `note`, tuned to `frequency` hertz, struck by `hammer` at the
/// speeds `touch` gives, ending on the board at `bridge`, prepared for `sampleRate`, its partials
/// above `hearing.from` heard directly as `hearing` says (by default none: every partial pushes
/// on the board).
[[nodiscard]] StringKey makeStringKey(int note, double frequency,
                                      const engine_core::Valid<StringConfig>& config,
                                      const engine_core::Valid<HammerConfig>& hammer,
                                      const engine_core::Valid<TouchConfig>& touch,
                                      double sampleRate, const KeyBridge& bridge,
                                      const KeyHearing& hearing = {}) noexcept;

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

/// Adds the string's force on its bridge into `out.body`, and what's heard of it directly into
/// `out.heard`, and returns its new state. What the other keys push on it, `out.drive`, if any,
/// moves its strings (see `SympathyCoeffs`); each partial takes what it's been pushed every
/// `chunkSize` samples, when its modes are put right.
[[nodiscard]] StringKey renderAdd(StringKey key, engine_core::KeySound out) noexcept;

/// `live` with the settings of `fresh` (the same key, built from new settings), keeping its
/// sound: each mode's displacement carries on, so a ringing string changes pitch or decay
/// without a click. Hammer, detail and hearing changes (the board's pose) are heard from the next
/// strike: they shape the strike or what's heard of it, and changing a ringing partial's weight or
/// heard gains would make it jump. (A hammer still on the
/// string meets the new felt at once; that moves the string, not its sound, so nothing jumps.)
[[nodiscard]] StringKey adopt(StringKey live, const StringKey& fresh) noexcept;

/// True when the key has died away below its silence threshold, whether held or released, and
/// its hammer has left the string.
[[nodiscard]] bool isSilent(const StringKey& key) noexcept;

/// True while the other keys can move the key's strings: its damper is off, or it has none (step
/// 6.6).
[[nodiscard]] bool undamped(const StringKey& key) noexcept;

/// True when `drive`, what the other keys push on it over a stretch (see `SympathyCoeffs`), could
/// make it heard, once its partials answer it: a silent key it stirs is woken.
[[nodiscard]] bool stirred(const StringKey& key, std::span<const float> drive) noexcept;

} // namespace pianolab::models
