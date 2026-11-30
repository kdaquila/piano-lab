#include <pianolab/live/problems.hpp>
#include <pianolab/logging/log.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <vector>

namespace live = pianolab::live;
using pianolab::logging::LogLevel;

namespace {

live::Problem noMidi() {
    return {.level = LogLevel::Warning, .message = "no MIDI inputs found"};
}

live::Problem noOutput() {
    return {.level = LogLevel::Error, .message = "no audio output found"};
}

live::Problem busy() {
    return {.level = LogLevel::Warning, .message = "Pads couldn't be opened"};
}

/// `problems` as `ProblemNews::all` holds a changed list.
std::optional<std::vector<live::Problem>> changedTo(std::vector<live::Problem> problems) {
    return problems;
}

} // namespace

TEST_CASE("a problem reported for the first time has begun, and changes the list") {
    live::ProblemBoard board;
    const auto news = live::reportProblems(board, live::ProblemSource::Midi, {noMidi()});
    CHECK(news.begun == std::vector{noMidi()});
    CHECK(news.all == changedTo({noMidi()}));
}

TEST_CASE("a problem reported again is logged once and changes nothing") {
    live::ProblemBoard board;
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Midi, {noMidi()}));
    const auto news = live::reportProblems(board, live::ProblemSource::Midi, {noMidi()});
    CHECK(news.begun.empty());
    CHECK_FALSE(news.all.has_value());
}

TEST_CASE("a problem no longer reported has ended") {
    live::ProblemBoard board;
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Midi, {noMidi()}));
    const auto news = live::reportProblems(board, live::ProblemSource::Midi, {});
    CHECK(news.begun.empty());
    CHECK(news.all == changedTo({}));
    CHECK(live::allProblems(board).empty());
}

TEST_CASE("one part's report leaves the other part's problems alone") {
    live::ProblemBoard board;
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Audio, {noOutput()}));
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Midi, {noMidi()}));
    const auto news = live::reportProblems(board, live::ProblemSource::Midi, {busy()});
    CHECK(news.begun == std::vector{busy()});
    CHECK(news.all == changedTo({noOutput(), busy()}));
}

TEST_CASE("errors come before warnings, each in the order reported") {
    live::ProblemBoard board;
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Midi, {noMidi(), busy()}));
    static_cast<void>(live::reportProblems(board, live::ProblemSource::Audio, {noOutput()}));
    CHECK(live::allProblems(board) == std::vector{noOutput(), noMidi(), busy()});
}

TEST_CASE("the same problem twice in one report begins once") {
    live::ProblemBoard board;
    const auto news = live::reportProblems(board, live::ProblemSource::Midi, {busy(), busy()});
    CHECK(news.begun == std::vector{busy()});
}
