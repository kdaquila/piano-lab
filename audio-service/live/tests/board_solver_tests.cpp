// Tests for the board solver (step 6.3): the soundboard solved off the main thread, only the latest
// board asked for answered.

#include <pianolab/live/board_solver.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <optional>
#include <thread>

namespace {

namespace live = pianolab::live;
namespace models = pianolab::models;

/// What `solver` gives within a minute, or nothing.
std::optional<live::SolvedBoard> waitFor(live::BoardSolver& solver) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    while (std::chrono::steady_clock::now() < until) {
        if (auto solved = solver.take()) {
            return solved;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return std::nullopt;
}

models::StringConfig uprightStrings() {
    models::StringConfig strings;
    strings.length = models::lengthCurve(models::uprightScale);
    return strings;
}

} // namespace

TEST_CASE("a board asked for is solved off the main thread, and given once") {
    live::BoardSolver solver;
    const auto request = solver.solve(models::uprightBoard, uprightStrings());
    const auto solved = waitFor(solver);
    REQUIRE(solved.has_value());
    if (!solved.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& solvedValue = *solved;
    CHECK(solvedValue.request == request);
    REQUIRE(solvedValue.modes != nullptr);
    CHECK_FALSE(solvedValue.modes->frequencies.empty());
    CHECK(solvedValue.seconds > 0.0);
    CHECK_FALSE(solver.take().has_value());
}

TEST_CASE("only the latest board asked for is answered") {
    live::BoardSolver solver;
    models::SoundboardConfig thicker = models::uprightBoard;
    thicker.thickness = thicker.edgeThickness = 10.0;
    static_cast<void>(solver.solve(models::uprightBoard, uprightStrings()));
    const auto latest = solver.solve(thicker, uprightStrings());
    const auto solved = waitFor(solver);
    REQUIRE(solved.has_value());
    if (!solved.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& solvedValue = *solved;
    CHECK(solvedValue.request == latest);
}

TEST_CASE("a board that can't be solved is answered with no modes") {
    live::BoardSolver solver;
    models::SoundboardConfig crossed = models::concertGrandBoard;
    crossed.bendY = -1000.0;
    static_cast<void>(solver.solve(crossed, models::StringConfig{}));
    const auto solved = waitFor(solver);
    REQUIRE(solved.has_value());
    if (!solved.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& solvedValue = *solved;
    CHECK(solvedValue.modes == nullptr);
}

TEST_CASE("a solver is stopped and gone while it solves, without finishing the solve") {
    // The concert grand's board with close ribs: about 10 s to solve to the highest frequency.
    models::SoundboardConfig slow = models::concertGrandBoard;
    slow.ribSpacing = 80.0;
    models::StringConfig strings;
    strings.length = models::lengthCurve(models::concertGrandScale);
    const auto start = std::chrono::steady_clock::now();
    {
        live::BoardSolver solver;
        static_cast<void>(solver.solve(slow, strings));
        std::this_thread::sleep_for(std::chrono::milliseconds(500)); // solving by now
    }
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    CHECK(took.count() < 5.0); // the factorising first, uninterrupted, and never the whole solve
}
