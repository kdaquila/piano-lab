#pragma once

#include <pianolab/logging/log.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/// The lasting problems: those true until something changes (no MIDI input plugged in, an audio
/// output that wouldn't open), as opposed to one-off news (notes dropped). Each part of the live
/// side reports all of its own problems at once, whenever it looks again; this works out which
/// began, to log, and whether the whole list changed, to send. Plain data, with no JUCE.
namespace pianolab::live {

/// A lasting problem.
struct Problem {
    logging::LogLevel level = logging::LogLevel::Warning; ///< warning or error
    std::string message;                                  ///< what's wrong, for people
    /// Equal when the level and the message are.
    friend bool operator==(const Problem&, const Problem&) = default;
};

/// The part of the live side that reports a problem.
enum class ProblemSource : std::uint8_t {
    Audio, ///< the audio output: looked at each time the devices open
    Midi,  ///< the MIDI inputs: looked at each time they're opened or closed
};

/// How many `ProblemSource`s there are.
inline constexpr std::size_t problemSourceCount = 2;

/// Every lasting problem, by the part that reported it.
struct ProblemBoard {
    std::array<std::vector<Problem>, problemSourceCount> bySource;
};

/// What changed when a part reported its problems.
struct ProblemNews {
    std::vector<Problem> begun; ///< the part's problems that weren't true before, to log
    /// Every problem now (see `allProblems`), when that changed (an empty list: all's well now);
    /// no value when it didn't change.
    std::optional<std::vector<Problem>> all;
};

/// Every problem on `board`: errors first, then warnings, each in the order reported (audio's
/// before MIDI's).
[[nodiscard]] std::vector<Problem> allProblems(const ProblemBoard& board);

/// Replaces `source`'s problems on `board` with `now`, the whole of them, and says what changed.
/// A problem `now` repeats (same level and message) hasn't begun again, so it's logged once
/// however often it's reported.
[[nodiscard]] ProblemNews reportProblems(ProblemBoard& board, ProblemSource source,
                                         std::vector<Problem> now);

} // namespace pianolab::live
