// Tests for the soundboard's design and layout (step 6.2): the outline, the ribs, and where each
// key's strings meet their bridge, worked out from how they lie and how long they are.

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;

/// The strings of `design`'s piano, as its preset sets them.
models::StringConfig stringsOf(const models::PianoDesign& design) {
    models::StringConfig strings;
    strings.length = models::lengthCurve(*design.strings);
    return strings;
}

/// The distance between `a` and `b`, in metres.
double distance(models::BoardPoint a, models::BoardPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

/// The index of MIDI `note`'s key.
std::size_t keyOf(int note) {
    return static_cast<std::size_t>(note - ec::lowestNote);
}

} // namespace

TEST_CASE("every piano's strings all end on its own board") {
    for (const auto& design : models::pianoDesigns) {
        INFO(std::string(design.strings->name));
        const auto layout = models::layOutSoundboard(design.board, stringsOf(design));
        CHECK_FALSE(layout.outlineCrosses);
        for (std::size_t k = 0; k < ec::keyCount; ++k) {
            INFO("key " << k);
            CHECK(layout.keys.at(k).onBoard);
            CHECK(layout.keys.at(k).bassBridge == (k < design.board.bassBridgeKeys));
        }
    }
}

TEST_CASE("the concert grand's strings meet the bridges where its source puts them") {
    // Their six measured strings' bridge points (INRIA RT-0425, 2012, appendix A), in their frame,
    // whose spine is 37 mm from x = 0 (read from their figure 2), moved onto ours. Their table
    // gives centimetres, and our layout is a straight line of front ends and two angles a section,
    // which follows their 84 points to 3 cm (rms), so each is checked to 6 cm.
    struct Measured {
        int note;
        double x;
        double y;
    };
    constexpr double spine = 0.037;
    for (const Measured m : {Measured{.note = 27, .x = 0.46, .y = 1.63},    // D#1
                             Measured{.note = 36, .x = 0.59, .y = 1.26},    // C2
                             Measured{.note = 53, .x = 0.51, .y = 0.80},    // F3
                             Measured{.note = 73, .x = 0.88, .y = 0.23},    // C#5
                             Measured{.note = 91, .x = 1.16, .y = 0.05},    // G6
                             Measured{.note = 96, .x = 1.24, .y = 0.02}}) { // C7
        INFO("note " << m.note);
        const auto layout =
            models::layOutSoundboard(models::concertGrandBoard, models::StringConfig{});
        CHECK(distance(layout.keys.at(keyOf(m.note)).bridge, {.x = m.x - spine, .y = m.y}) < 0.06);
    }
}

TEST_CASE("lengthening a string moves its bridge point along it, by as much") {
    models::StringConfig strings;
    const auto before = models::layOutSoundboard(models::concertGrandBoard, strings);
    const double c4 = ec::curveAt(strings.length, 60);
    strings.length = ec::Curve{{ec::lowestNote, ec::curveAt(strings.length, ec::lowestNote)},
                               {59, ec::curveAt(strings.length, 59)},
                               {60, c4 + 100.0},
                               {61, ec::curveAt(strings.length, 61)},
                               {ec::highestNote, ec::curveAt(strings.length, ec::highestNote)}};
    const auto after = models::layOutSoundboard(models::concertGrandBoard, strings);
    const auto& was = before.keys.at(keyOf(60));
    const auto& now = after.keys.at(keyOf(60));
    CHECK(now.start == was.start);
    CHECK_THAT(distance(now.bridge, was.bridge), WithinAbs(0.1, 1e-9));
    CHECK_THAT(distance(now.bridge, now.start), WithinAbs((c4 + 100.0) / 1000.0, 1e-9));
}

TEST_CASE("an upright's board is a rectangle with its ribs evenly across it") {
    const auto layout = models::layOutSoundboard(models::uprightBoard, models::StringConfig{});
    REQUIRE(layout.outline.size() == 4);
    CHECK_THAT(layout.outline.at(2).x, WithinAbs(1.39, 1e-12));
    CHECK_THAT(layout.outline.at(2).y, WithinAbs(0.91, 1e-12));
    REQUIRE(layout.ribs.size() == models::uprightBoard.ribs);
    const double angle = models::uprightBoard.ribAngle * std::numbers::pi / 180.0;
    for (std::size_t r = 0; r + 1 < layout.ribs.size(); ++r) {
        const auto a = layout.ribs.at(r).from;
        const auto b = layout.ribs.at(r + 1).from;
        // The distance between neighbouring ribs, across them.
        const double apart =
            std::abs((-(b.x - a.x) * std::sin(angle)) + ((b.y - a.y) * std::cos(angle)));
        CHECK_THAT(apart, WithinAbs(0.130, 1e-9));
    }
    for (const auto& rib : layout.ribs) {
        // Each runs from edge to edge, at its angle.
        CHECK_THAT(std::atan2(rib.to.y - rib.from.y, rib.to.x - rib.from.x),
                   WithinAbs(angle, 1e-9));
        for (const auto p : {rib.from, rib.to}) {
            const bool onEdge = std::abs(p.x) < 1e-9 || std::abs(p.x - 1.39) < 1e-9 ||
                                std::abs(p.y) < 1e-9 || std::abs(p.y - 0.91) < 1e-9;
            CHECK(onEdge);
        }
    }
}

TEST_CASE("a grand's ribs are as many as it has, unless one would miss the board") {
    const auto layout = models::layOutSoundboard(models::concertGrandBoard, models::StringConfig{});
    CHECK(layout.ribs.size() == models::concertGrandBoard.ribs);
    CHECK(layout.outline.size() > 40); // the bent side's curve
}

TEST_CASE("a rib through the board's corners runs between them; one along its edge is none") {
    // A square board, 1 m a side.
    models::SoundboardConfig square = models::uprightBoard;
    square.width = square.length = square.cheekLength = square.tailWidth = 1000.0;
    square.bendX = square.bendY = 1000.0;
    // A diagonal through two corners.
    square.ribs = 1;
    square.ribAngle = 45.0;
    auto layout = models::layOutSoundboard(square, models::StringConfig{});
    REQUIRE(layout.ribs.size() == 1);
    CHECK_THAT(std::hypot(layout.ribs[0].to.x - layout.ribs[0].from.x,
                          layout.ribs[0].to.y - layout.ribs[0].from.y),
               WithinAbs(std::numbers::sqrt2, 1e-9));
    // Three across, half a metre apart: the outer two lie along the front edge and the tail.
    square.ribs = 3;
    square.ribSpacing = 500.0;
    square.ribAngle = 0.0;
    layout = models::layOutSoundboard(square, models::StringConfig{});
    REQUIRE(layout.ribs.size() == 1);
    CHECK_THAT(layout.ribs[0].from.y, WithinAbs(0.5, 1e-9));
}

TEST_CASE("a bent side swung past the front edge is reported as crossing the outline") {
    models::SoundboardConfig board = models::concertGrandBoard;
    board.bendY = -1000.0;
    CHECK(models::layOutSoundboard(board, models::StringConfig{}).outlineCrosses);
}

TEST_CASE("a string too long for its board ends off it, and says so") {
    models::StringConfig strings;
    strings.length = ec::Curve{{ec::lowestNote, 5000.0}};
    const auto layout = models::layOutSoundboard(models::uprightBoard, strings);
    CHECK_FALSE(layout.keys.at(0).onBoard);
}

TEST_CASE("the board's settings are checked like every other") {
    models::SoundboardConfig board;
    board.ribs = 1000;
    board.width = -1.0;
    const auto validated = models::validate(board, "soundboard.");
    CHECK(validated.errors.size() == 2);
    CHECK(validated.config->ribs == models::SoundboardConfig{}.ribs);
    CHECK(validated.config->width == models::SoundboardConfig{}.width);
}
