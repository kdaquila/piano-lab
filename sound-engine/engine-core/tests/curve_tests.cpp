#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

namespace ec = pianolab::engine_core;
using Catch::Matchers::WithinRel;

TEST_CASE("one point is the same all along the keyboard") {
    const ec::Curve curve{{60, 2.5}};
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        CHECK(ec::curveAt(curve, note) == 2.5);
    }
}

TEST_CASE("two points make a straight line on a log scale, as the low and high settings did") {
    const double low = 11.0;
    const double high = 3.5;
    const ec::Curve curve{{ec::lowestNote, low}, {ec::highestNote, high}};
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const double along = static_cast<double>(note - ec::lowestNote) /
                             static_cast<double>(ec::highestNote - ec::lowestNote);
        CHECK_THAT(ec::curveAt(curve, note), WithinRel(low * std::pow(high / low, along), 1e-12));
    }
}

TEST_CASE("it's level beyond its first and last points") {
    const ec::Curve curve{{40, 2.0}, {80, 4.0}};
    CHECK(ec::curveAt(curve, ec::lowestNote) == 2.0);
    CHECK(ec::curveAt(curve, 40) == 2.0);
    CHECK(ec::curveAt(curve, 80) == 4.0);
    CHECK(ec::curveAt(curve, ec::highestNote) == 4.0);
}

TEST_CASE("between points it follows SciPy's monotone cubic through the logarithms") {
    // Reference values from scipy.interpolate.PchipInterpolator on log(value), exponentiated.
    const ec::Curve falling{{21, 11.0}, {40, 9.0}, {64, 6.0}, {90, 5.5}, {108, 3.5}};
    const std::vector<std::pair<int, double>> fallingAt{
        {25, 10.635185558251951}, {33, 9.798154827188027},  {50, 7.497504881892548},
        {60, 6.2357253403177175}, {70, 5.850812872044539},  {80, 5.717736296952347},
        {95, 5.142112262604789},  {100, 4.540313382428138}, {107, 3.6212069096629382}};
    for (const auto& [note, value] : fallingAt) {
        CHECK_THAT(ec::curveAt(falling, note), WithinRel(value, 1e-12));
    }
    const ec::Curve peaked{{21, 1.0}, {50, 8.0}, {70, 2.0}, {108, 4.0}};
    const std::vector<std::pair<int, double>> peakedAt{
        {30, 3.129052867410991},  {45, 7.583796502342246},  {55, 6.441961327797015},
        {65, 2.4837156241469676}, {80, 2.0254243919095862}, {100, 2.8128921430423}};
    for (const auto& [note, value] : peakedAt) {
        CHECK_THAT(ec::curveAt(peaked, note), WithinRel(value, 1e-12));
    }
}

TEST_CASE("it passes through its points and never overshoots them") {
    const ec::Curve curve{{21, 1.0}, {30, 50.0}, {31, 2.0}, {60, 2.0}, {70, 30.0}, {108, 0.5}};
    const auto points = curve.points();
    for (const auto& point : points) {
        CHECK(ec::curveAt(curve, point.note) == point.value);
    }
    for (std::size_t k = 0; k + 1 < points.size(); ++k) {
        const double low = std::min(points[k].value, points[k + 1].value);
        const double high = std::max(points[k].value, points[k + 1].value);
        for (int note = points[k].note; note <= points[k + 1].note; ++note) {
            const double value = ec::curveAt(curve, note);
            CHECK(value >= low * (1.0 - 1e-12));
            CHECK(value <= high * (1.0 + 1e-12));
        }
    }
}

TEST_CASE("points on neighbouring keys make a step, level either side") {
    // Like the bass strings' jump in weight where their winding starts.
    const ec::Curve curve{{21, 10.0}, {47, 10.0}, {48, 1.0}, {108, 1.0}};
    for (int note = ec::lowestNote; note <= 47; ++note) {
        CHECK_THAT(ec::curveAt(curve, note), WithinRel(10.0, 1e-12));
    }
    for (int note = 48; note <= ec::highestNote; ++note) {
        CHECK_THAT(ec::curveAt(curve, note), WithinRel(1.0, 1e-12));
    }
}

TEST_CASE("only the first points fit in a curve") {
    std::vector<ec::CurvePoint> many;
    many.reserve(ec::maxCurvePoints + 8);
    for (int note = 0; note < static_cast<int>(ec::maxCurvePoints) + 8; ++note) {
        many.emplace_back(note, 1.0);
    }
    const ec::Curve curve(many);
    REQUIRE(curve.points().size() == ec::maxCurvePoints);
    CHECK(curve.points().back().note == static_cast<int>(ec::maxCurvePoints) - 1);
}

TEST_CASE("a curve's problems are said plainly") {
    CHECK(ec::curveProblem(ec::Curve{{21, 1.0}, {108, 2.0}}, 0.5, 5.0, "g") == std::nullopt);
    CHECK(ec::curveProblem(ec::Curve{}, 0.5, 5.0, "g") == "a curve needs at least one point");
    CHECK(ec::curveProblem(ec::Curve{{21, 1.0}, {109, 2.0}}, 0.5, 5.0, "g") ==
          "point 2 is at key 109, off the keyboard (21-108)");
    CHECK(ec::curveProblem(ec::Curve{{60, 1.0}, {50, 2.0}}, 0.5, 5.0, "g") ==
          "point 2 is at key 50, not after point 1's key 60");
    CHECK(ec::curveProblem(ec::Curve{{60, 1.0}, {60, 2.0}}, 0.5, 5.0, "g") ==
          "point 2 is at key 60, not after point 1's key 60");
    CHECK(ec::curveProblem(ec::Curve{{60, 7.0}}, 0.5, 5.0, "g") ==
          "point 1's value 7 g is outside 0.5-5 g");
    CHECK(ec::curveProblem(ec::Curve{{60, std::numeric_limits<double>::quiet_NaN()}}, 0.5, 5.0,
                           "") == "point 1's value nan is outside 0.5-5");
}

TEST_CASE("a curve is written as its points") {
    CHECK(ec::formatCurve(ec::Curve{{21, 11.0}, {108, 3.5}}) == "[[21, 11], [108, 3.5]]");
    CHECK(ec::formatCurve(ec::Curve{}) == "[]");
}

namespace {

struct Shaped {
    ec::Curve shape{{21, 2.0}, {108, 1.0}};
};

inline constexpr std::tuple shapedFields{ec::CurveField<Shaped>{
    .name = "shape",
    .member = &Shaped::shape,
    .min = 0.5,
    .max = 4.0,
    .unit = "m",
    .description = "A shape",
    .replacesLow = "",
    .replacesHigh = "",
    .integer = false,
}};

} // namespace

TEST_CASE("validation keeps a valid curve and replaces a bad one whole, saying why") {
    std::vector<ec::Error> errors;
    const Shaped good{.shape = {{30, 1.0}, {60, 3.0}, {90, 0.5}}};
    CHECK(ec::checkFields(good, "test.", shapedFields, errors).shape == good.shape);
    CHECK(errors.empty());

    const Shaped bad{.shape = {{30, 1.0}, {60, 9.0}}};
    CHECK(ec::checkFields(bad, "test.", shapedFields, errors).shape == Shaped{}.shape);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].message == "test.shape: point 2's value 9 m is outside 0.5-4 m; using the "
                               "default [[21, 2], [108, 1]]");
}
