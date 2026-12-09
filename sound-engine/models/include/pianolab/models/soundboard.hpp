#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <vector>

/// The soundboard, described as a piano maker builds it (step 6.2): its outline, its ribs, and how
/// the strings lie across it. From that and the strings' lengths, `layOutSoundboard` works out
/// where every key's strings meet their bridge.
///
/// The board is drawn in its own plane, in millimetres in the settings and metres in the layout:
/// x runs across the keyboard, from the bass side (the spine, x = 0) to the treble side; y runs
/// along the strings, away from where they start (on a grand, from the keyboard toward the tail;
/// on an upright, down from the top of the board). The board's front edge is y = 0, and the
/// strings start beyond it, over the pin block, at negative y.
namespace pianolab::models {

/// The soundboard's design. The defaults are the concert grand's (see `concertGrandBoard`).
///
/// The outline is the board's edge, in order: the front edge from the spine to the cheek
/// (`width`), the cheek (`cheekLength`), the bent side, a curve from the cheek's end to the tail,
/// the tail (`tailWidth` from the spine), and the spine (`length`). The bent side is a cubic
/// Bézier curve: it leaves the cheek toward the point (`bendX`, `bendY`) and reaches the tail
/// running along it, from `tailCurve` beyond the tail's end. An upright's board is a rectangle:
/// its cheek runs the whole length and its tail the whole width, so there's no bent side.
///
/// Each key's strings start on a straight line, the line of their front ends (the agraffes or the
/// capo bar), which crosses the spine at `stringStart` and rises at `stringStartAngle`. The keys
/// are in two sections: the bass, the lowest `bassBridgeKeys` keys, whose strings cross over the
/// others to the bass bridge, and the treble, the rest, on the treble bridge. Across each section
/// the strings' front ends are evenly spaced along that line, from the first key's to the last
/// key's (their x), and their angle (from the y axis, toward the treble positive) changes evenly
/// from the first key's to the last key's. Each string runs from its front end for its speaking
/// length (`string.length`), and ends on its bridge there.
///
/// The ribs are scalloped: each stands `ribHeight` tall along its middle and slopes straight
/// down to `ribEndHeight` over the last `ribTaper` at each end, leaving the board's rim
/// supple. The defaults are an upright's measured by Ege, Boutillon and David (2013): about 5 mm
/// at the ends over 10 to 25 cm (step 9.3).
struct SoundboardConfig {
    double width = 1355.0;      ///< mm: the front edge, from the spine to the cheek
    double length = 1941.0;     ///< mm: the spine
    double cheekLength = 275.0; ///< mm: the cheek, the straight treble side at the front
    double tailWidth = 602.0;   ///< mm: the tail, from the spine to where the bent side meets it
    double tailCurve = 437.0;   ///< mm: how far beyond the tail's end the bent side starts to turn
    double bendX = 613.0;       ///< mm: where the bent side heads as it leaves the cheek (x)
    double bendY = 507.0;       ///< mm: where the bent side heads as it leaves the cheek (y)
    std::size_t ribs = 17;      ///< how many ribs
    double ribSpacing = 122.0;  ///< mm between neighbouring ribs, centre to centre
    double ribAngle = 35.5;     ///< degrees from the x axis (the front edge), toward the tail
    double ribWidth = 25.0;     ///< mm: each rib's width, on the board
    double ribHeight = 26.0;    ///< mm: each rib's height below the board
    double ribEndHeight = 5.0;  ///< mm: its height at its ends, scalloped down toward them
    double ribTaper = 150.0;    ///< mm: how far in from each end the scallop runs
    double thickness = 9.0;     ///< mm: the board's thickness in its middle
    double edgeThickness = 6.0; ///< mm: its thickness at the rim, thinning toward it
    double bridgeHeight = 30.0; ///< mm: the treble bridge's height above the board
    double bassBridgeHeight = 55.0; ///< mm: the bass bridge's
    double bridgeWidth = 30.0;      ///< mm: each bridge's width
    double spruceDensity = 390.0;   ///< kg/m^3: the board's and ribs' spruce
    double spruceAlongGrain = 11.6; ///< GPa: its Young's modulus along the grain
    double spruceAcrossGrain = 0.9; ///< GPa: across the grain
    double spruceShear = 0.75;      ///< GPa: its shear modulus in the board's plane
    double sprucePoisson = 0.37;    ///< its Poisson ratio, across from along the grain
    /// How much of its energy each mode loses a cycle, over 2 pi: as Ege, Boutillon and David
    /// measured on a board in its piano, 2.3% on average below 1.2 kHz (arXiv:1212.2323; step
    /// 9.3, where it was 0.0119, fitted in 7.5 under a decay measure 9.2 replaced).
    double lossFactor = 0.023;
    double stringStart = -275.0;     ///< mm: where the strings' front-end line crosses the spine
    double stringStartAngle = 10.8;  ///< degrees the front-end line rises toward the treble
    double bassFirst = -146.0;       ///< mm: x of the lowest key's front end
    double bassLast = 139.0;         ///< mm: x of the bass section's highest key's front end
    double bassAngleFirst = 12.2;    ///< degrees: the lowest key's strings' angle
    double bassAngleLast = 18.6;     ///< degrees: the bass section's highest key's strings' angle
    double trebleFirst = 601.0;      ///< mm: x of the treble section's lowest key's front end
    double trebleLast = 1348.0;      ///< mm: x of the highest key's front end
    double trebleAngleFirst = -13.5; ///< degrees: the treble section's lowest key's angle
    double trebleAngleLast = -24.3;  ///< degrees: the highest key's strings' angle
    std::size_t bassBridgeKeys = 20; ///< how many keys from A0 up cross over to the bass bridge
    /// 1 when the board stands up in front of the player (an upright), 0 when it lies flat in
    /// front of and below them (a grand): where the player's ears are (hearing.hpp).
    std::size_t upright = 0;
    /// mm: how far the rim reaches below the board. The board's underside is heard round it
    /// (step 7.4): its sound goes along the board to the rim, down the rim and back up outside.
    /// Fitted to the references (steps 7.5 and 8.1).
    double rimDepth = 241.25;
    /// A grand's lid (step 8.2): 0 off, 1 open on its short stick, 2 on its full stick. Open, it
    /// reflects the board's sound (hearing.hpp). An upright has none over its board.
    std::size_t lid = 2;
    /// The rim (step 9.4): the laminated maple wall the board's edge is glued to, as deep as
    /// `rimDepth`. It gives: it bends up and down between the piano's three legs, carrying the
    /// iron plate, and the board's edge with it, so the board's lowest modes move the rim too and
    /// lose energy there. 0 thick holds the board's edge clamped, as before 9.4 (an upright's).
    double rimThickness = 82.6; ///< mm (a Steinway D's, 3 1/4 inches)
    double plateMass = 160.0;   ///< kg: the iron plate, borne by the rim
    /// The rim and case's loss factor: a mode loses energy as the board does in the board, and
    /// as this in the rim, by the share of its motion in each. Miccoli et al. measured up to 4 %
    /// of critical damping on a grand's board once glued into its rim, 0.4 to 1 % before (Appl.
    /// Acoust. 2017).
    double rimLoss = 0.08;
};

/// Every `SoundboardConfig` setting, declared once: name, range, unit and description.
inline constexpr std::tuple soundboardConfigFields{
    engine_core::Field<SoundboardConfig, double>{
        .name = "width",
        .member = &SoundboardConfig::width,
        .min = 300.0,
        .max = 3000.0,
        .unit = "mm",
        .description = "The board's front edge, from the spine to the cheek",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "length",
        .member = &SoundboardConfig::length,
        .min = 300.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "The board's spine, its straight bass side",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "cheekLength",
        .member = &SoundboardConfig::cheekLength,
        .min = 0.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "The cheek, the straight treble side at the front (the length: none bent)",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "tailWidth",
        .member = &SoundboardConfig::tailWidth,
        .min = 0.0,
        .max = 3000.0,
        .unit = "mm",
        .description = "The tail, from the spine to where the bent side meets it",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "tailCurve",
        .member = &SoundboardConfig::tailCurve,
        .min = 0.0,
        .max = 3000.0,
        .unit = "mm",
        .description = "How far beyond the tail's end the bent side starts to turn into it",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bendX",
        .member = &SoundboardConfig::bendX,
        .min = -1000.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "Where the bent side heads as it leaves the cheek: across",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bendY",
        .member = &SoundboardConfig::bendY,
        .min = -1000.0,
        .max = 5000.0,
        .unit = "mm",
        .description = "Where the bent side heads as it leaves the cheek: along",
    },
    engine_core::Field<SoundboardConfig, std::size_t>{
        .name = "ribs",
        .member = &SoundboardConfig::ribs,
        .min = 0,
        .max = 40,
        .unit = "ribs",
        .description = "How many ribs are glued across the board's grain",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribSpacing",
        .member = &SoundboardConfig::ribSpacing,
        .min = 20.0,
        .max = 500.0,
        .unit = "mm",
        .description = "Between neighbouring ribs, centre to centre",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribAngle",
        .member = &SoundboardConfig::ribAngle,
        .min = -90.0,
        .max = 90.0,
        .unit = "°",
        .description = "The ribs' angle from the front edge, toward the tail",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribWidth",
        .member = &SoundboardConfig::ribWidth,
        .min = 5.0,
        .max = 100.0,
        .unit = "mm",
        .description = "Each rib's width, where it's glued to the board",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribHeight",
        .member = &SoundboardConfig::ribHeight,
        .min = 0.0,
        .max = 100.0,
        .unit = "mm",
        .description = "Each rib's height below the board",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribEndHeight",
        .member = &SoundboardConfig::ribEndHeight,
        .min = 0.0,
        .max = 100.0,
        .unit = "mm",
        .description = "Each rib's height at its ends: ribs are scalloped down toward them",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "ribTaper",
        .member = &SoundboardConfig::ribTaper,
        .min = 0.0,
        .max = 1000.0,
        .unit = "mm",
        .description = "How far in from each end of a rib its scallop runs",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "thickness",
        .member = &SoundboardConfig::thickness,
        .min = 2.0,
        .max = 30.0,
        .unit = "mm",
        .description = "The board's thickness in its middle",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "edgeThickness",
        .member = &SoundboardConfig::edgeThickness,
        .min = 2.0,
        .max = 30.0,
        .unit = "mm",
        .description = "The board's thickness at the rim: it thins toward it from the middle",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bridgeHeight",
        .member = &SoundboardConfig::bridgeHeight,
        .min = 0.0,
        .max = 150.0,
        .unit = "mm",
        .description = "The treble bridge's height above the board",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bassBridgeHeight",
        .member = &SoundboardConfig::bassBridgeHeight,
        .min = 0.0,
        .max = 150.0,
        .unit = "mm",
        .description = "The bass bridge's height above the board",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bridgeWidth",
        .member = &SoundboardConfig::bridgeWidth,
        .min = 5.0,
        .max = 150.0,
        .unit = "mm",
        .description = "Each bridge's width on the board",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "spruceDensity",
        .member = &SoundboardConfig::spruceDensity,
        .min = 200.0,
        .max = 800.0,
        .unit = "kg/m^3",
        .description = "The density of the board's spruce (and its ribs')",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "spruceAlongGrain",
        .member = &SoundboardConfig::spruceAlongGrain,
        .min = 1.0,
        .max = 30.0,
        .unit = "GPa",
        .description = "How stiff the spruce is along its grain (its Young's modulus)",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "spruceAcrossGrain",
        .member = &SoundboardConfig::spruceAcrossGrain,
        .min = 0.05,
        .max = 5.0,
        .unit = "GPa",
        .description = "How stiff the spruce is across its grain",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "spruceShear",
        .member = &SoundboardConfig::spruceShear,
        .min = 0.05,
        .max = 5.0,
        .unit = "GPa",
        .description = "The spruce's shear modulus in the board's plane",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "sprucePoisson",
        .member = &SoundboardConfig::sprucePoisson,
        .min = 0.0,
        .max = 0.6,
        .unit = "",
        .description =
            "The spruce's Poisson ratio: how it narrows across the grain when stretched along it",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "lossFactor",
        .member = &SoundboardConfig::lossFactor,
        .min = 0.001,
        .max = 0.2,
        .unit = "",
        .description = "How fast the board's modes die: the share of a mode's energy lost each "
                       "cycle, over 2 pi (real boards about 0.023, Ege and Boutillon)",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "stringStart",
        .member = &SoundboardConfig::stringStart,
        .min = -2000.0,
        .max = 2000.0,
        .unit = "mm",
        .description = "Where the line of the strings' front ends crosses the spine",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "stringStartAngle",
        .member = &SoundboardConfig::stringStartAngle,
        .min = -60.0,
        .max = 60.0,
        .unit = "°",
        .description = "How steeply the line of the strings' front ends rises toward the treble",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bassFirst",
        .member = &SoundboardConfig::bassFirst,
        .min = -2000.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "Across: where the lowest key's strings start",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bassLast",
        .member = &SoundboardConfig::bassLast,
        .min = -2000.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "Across: where the bass bridge's highest key's strings start",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bassAngleFirst",
        .member = &SoundboardConfig::bassAngleFirst,
        .min = -80.0,
        .max = 80.0,
        .unit = "°",
        .description = "The lowest key's strings' angle, toward the treble",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "bassAngleLast",
        .member = &SoundboardConfig::bassAngleLast,
        .min = -80.0,
        .max = 80.0,
        .unit = "°",
        .description = "The bass bridge's highest key's strings' angle, toward the treble",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "trebleFirst",
        .member = &SoundboardConfig::trebleFirst,
        .min = -2000.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "Across: where the treble bridge's lowest key's strings start",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "trebleLast",
        .member = &SoundboardConfig::trebleLast,
        .min = -2000.0,
        .max = 4000.0,
        .unit = "mm",
        .description = "Across: where the highest key's strings start",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "trebleAngleFirst",
        .member = &SoundboardConfig::trebleAngleFirst,
        .min = -80.0,
        .max = 80.0,
        .unit = "°",
        .description = "The treble bridge's lowest key's strings' angle, toward the treble",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "trebleAngleLast",
        .member = &SoundboardConfig::trebleAngleLast,
        .min = -80.0,
        .max = 80.0,
        .unit = "°",
        .description = "The highest key's strings' angle, toward the treble",
    },
    engine_core::Field<SoundboardConfig, std::size_t>{
        .name = "bassBridgeKeys",
        .member = &SoundboardConfig::bassBridgeKeys,
        .min = 0,
        .max = engine_core::keyCount - 1,
        .unit = "keys",
        .description = "How many keys from A0 up cross over to the bass bridge",
    },
    engine_core::Field<SoundboardConfig, std::size_t>{
        .name = "upright",
        .member = &SoundboardConfig::upright,
        .min = 0,
        .max = 1,
        .unit = "",
        .description = "1 if the board stands up in front of the player (an upright), 0 if it lies "
                       "flat (a grand)",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "rimDepth",
        .member = &SoundboardConfig::rimDepth,
        .min = 0.0,
        .max = 1000.0,
        .unit = "mm",
        .description = "How far the rim reaches below the board: the board's underside is heard "
                       "round it, so a deeper rim cancels less of the bass",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "rimThickness",
        .member = &SoundboardConfig::rimThickness,
        .min = 0.0,
        .max = 300.0,
        .unit = "mm",
        .description = "The rim's thickness: it bends between the legs, carrying the plate, and "
                       "the board's edge with it (0 holds the board's edge clamped)",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "plateMass",
        .member = &SoundboardConfig::plateMass,
        .min = 0.0,
        .max = 500.0,
        .unit = "kg",
        .description = "The iron plate's mass, borne by the rim",
    },
    engine_core::Field<SoundboardConfig, double>{
        .name = "rimLoss",
        .member = &SoundboardConfig::rimLoss,
        .min = 0.001,
        .max = 0.5,
        .unit = "",
        .description = "How fast the rim and case lose a mode's energy, as the board's loss "
                       "factor: a mode loses as much as its motion is in the rim (real ones "
                       "about 0.08, Miccoli et al.)",
    },
    engine_core::Field<SoundboardConfig, std::size_t>{
        .name = "lid",
        .member = &SoundboardConfig::lid,
        .min = 0,
        .max = 2,
        .unit = "",
        .description =
            "A grand's lid: 0 off, 1 open on its short stick (about 7 degrees), 2 on its "
            "full stick (about 35 degrees), reflecting the board's sound",
    },
};

/// Validates `config`. Always returns a usable one: an out-of-range value is replaced with its
/// built-in default and reported as an `Error` named with `prefix`, e.g. "soundboard.ribs: ...".
[[nodiscard]] engine_core::Validated<SoundboardConfig> validate(const SoundboardConfig& config,
                                                                std::string_view prefix);

/// A point on the board's plane, in metres (see the top of this file).
struct BoardPoint {
    double x = 0.0;
    double y = 0.0;
    friend bool operator==(const BoardPoint&, const BoardPoint&) = default;
};

/// One rib, along its centre line.
struct Rib {
    BoardPoint from;
    BoardPoint to;
};

/// Where one key's strings lie: from their front end to their bridge.
struct KeyStrings {
    BoardPoint start;        ///< the front end, where they start to speak
    BoardPoint bridge;       ///< where they meet their bridge
    bool bassBridge = false; ///< on the bass bridge, not the treble one
    bool onBoard = false;    ///< the bridge point is on the board, inside its outline
};

/// The board laid out: everything a drawing of it from above shows.
struct SoundboardLayout {
    /// The outline, a closed polygon (the last point joins the first), counterclockwise from the
    /// spine's front corner.
    std::vector<BoardPoint> outline;
    /// True when the outline crosses itself, which no board can.
    bool outlineCrosses = false;
    /// The ribs, each as far as it lies on the board: a rib that leaves the board and comes back
    /// (across a concave bent side) is two.
    std::vector<Rib> ribs;
    double ribWidth = 0.0; ///< metres
    std::array<KeyStrings, engine_core::keyCount> keys{};
};

/// Lays the board out from its design and the strings' (their lengths).
[[nodiscard]] SoundboardLayout layOutSoundboard(const SoundboardConfig& board,
                                                const StringConfig& strings);

/// The concert grand's board: a Steinway D, from Chabassier and Duruflé (see docs/plan/
/// milestone-6.md, step 6.2).
inline constexpr SoundboardConfig concertGrandBoard{};

/// The smaller grand's board: a Steinway B. No source at hand describes it, so it's the concert
/// grand's, shortened as the B's case is (2.11 m against the D's 2.74 m), with its ribs at the same
/// spacing, as many as fit alike.
inline constexpr SoundboardConfig smallerGrandBoard{
    .width = 1355.0,
    .length = 1495.0,
    .cheekLength = 275.0,
    .tailWidth = 602.0,
    .tailCurve = 437.0,
    .bendX = 613.0,
    .bendY = 390.0,
    .ribs = 14,
    .ribSpacing = 122.0,
    .ribAngle = 35.5,
    .ribWidth = 25.0,
    .ribHeight = 26.0,
    .ribEndHeight = 5.0,
    .ribTaper = 150.0,
    .thickness = 9.0,
    .edgeThickness = 6.0,
    .bridgeHeight = 30.0,
    .bassBridgeHeight = 55.0,
    .bridgeWidth = 30.0,
    .spruceDensity = 390.0,
    .spruceAlongGrain = 11.6,
    .spruceAcrossGrain = 0.9,
    .spruceShear = 0.75,
    .sprucePoisson = 0.37,
    .lossFactor = 0.023,
    .stringStart = -275.0,
    .stringStartAngle = 10.8,
    .bassFirst = -146.0,
    .bassLast = 139.0,
    .bassAngleFirst = 12.2,
    .bassAngleLast = 18.6,
    .trebleFirst = 601.0,
    .trebleLast = 1348.0,
    .trebleAngleFirst = -13.5,
    .trebleAngleLast = -24.3,
    .bassBridgeKeys = 20,
    .plateMass = 120.0, // the B's lighter plate, its case shorter
};

/// The upright's board. No source at hand describes the Nyström's, so it's an upright's measured
/// by Ege, Boutillon and Rébillat (J. Sound Vib. 2013): a rectangle 1.39 m by 0.91 m with 11 ribs
/// about 13 cm apart, its grain 33 degrees from the long side. Its strings lie as an upright's
/// typically do, so that every key's bridge point lands on it.
inline constexpr SoundboardConfig uprightBoard{
    .width = 1390.0,
    .length = 910.0,
    .cheekLength = 910.0,
    .tailWidth = 1390.0,
    .tailCurve = 0.0,
    .bendX = 1390.0,
    .bendY = 910.0,
    .ribs = 11,
    .ribSpacing = 130.0,
    .ribAngle = 57.0,
    .ribWidth = 25.0,
    .ribHeight = 20.0,
    .ribEndHeight = 5.0,
    .ribTaper = 150.0,
    .thickness = 8.0,
    .edgeThickness = 8.0,
    .bridgeHeight = 30.0,
    .bassBridgeHeight = 55.0,
    .bridgeWidth = 30.0,
    .spruceDensity = 390.0,
    .spruceAlongGrain = 11.6,
    .spruceAcrossGrain = 0.9,
    .spruceShear = 0.75,
    .sprucePoisson = 0.37,
    .lossFactor = 0.023,
    .stringStart = -167.0,
    .stringStartAngle = 6.2,
    .bassFirst = 50.0,
    .bassLast = 300.0,
    .bassAngleFirst = 30.0,
    .bassAngleLast = 30.0,
    .trebleFirst = 400.0,
    .trebleLast = 1309.0,
    .trebleAngleFirst = -10.0,
    .trebleAngleLast = -10.0,
    .bassBridgeKeys = 32,
    .upright = 1,
    .rimThickness = 0.0, // an upright's board is held in its back's heavy frame
};

/// A whole piano as its maker designs it: its strings and the board they lie on, which fit each
/// other. Each is a preset (see `settings::describePresets` in the audio service).
struct PianoDesign {
    const StringScale* strings = nullptr;
    SoundboardConfig board;
};

/// The pianos, the concert grand first.
inline constexpr std::array pianoDesigns{
    PianoDesign{.strings = &concertGrandScale, .board = concertGrandBoard},
    PianoDesign{.strings = &smallerGrandScale, .board = smallerGrandBoard},
    PianoDesign{.strings = &uprightScale, .board = uprightBoard},
};

} // namespace pianolab::models
