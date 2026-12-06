#pragma once

#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

/// Solves the soundboard's modes off the main thread (step 6.3). Solving takes seconds, so it
/// runs on a worker thread of its own, never the audio thread or the thread answering the pipe.
/// Only the latest board asked for matters: asked again while solving, the solve in hand is
/// stopped, and the latest is solved next. Free of JUCE, so tests drive it.
namespace pianolab::live {

/// A board solved, or found unsolvable.
struct SolvedBoard {
    /// Which request it answers (see `BoardSolver::solve`).
    std::uint64_t request = 0;
    /// The modes, or nothing when the board can't be solved (an outline that crosses itself, or
    /// leaves no board inside).
    std::shared_ptr<const models::BoardModes> modes;
    double seconds = 0.0; ///< how long the solve took
};

class BoardSolver {
public:
    BoardSolver();
    BoardSolver(const BoardSolver&) = delete;
    BoardSolver& operator=(const BoardSolver&) = delete;
    BoardSolver(BoardSolver&&) = delete;
    BoardSolver& operator=(BoardSolver&&) = delete;
    /// Stops a solve in hand, and the worker.
    ~BoardSolver();

    /// Asks for `board`'s modes with `strings`; returns the request's number, counting from 1.
    std::uint64_t solve(const models::SoundboardConfig& board, const models::StringConfig& strings);

    /// The latest board solved since last asked, if it answers the latest request: a solve
    /// overtaken by a later request is never returned.
    [[nodiscard]] std::optional<SolvedBoard> take();

private:
    struct Request {
        std::uint64_t number = 0;
        models::SoundboardConfig board;
        models::StringConfig strings;
    };

    void run(const std::stop_token& stop);

    std::mutex mutex;
    std::condition_variable_any wake;
    std::uint64_t latest = 0;
    std::optional<Request> pending;
    std::optional<SolvedBoard> finished;
    std::stop_source cancel; ///< stops the solve in hand
    std::jthread worker;     ///< last, so it stops before the rest goes
};

} // namespace pianolab::live
