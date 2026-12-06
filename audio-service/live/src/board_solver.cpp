#include <pianolab/live/board_solver.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

namespace pianolab::live {

BoardSolver::BoardSolver() : worker([this](const std::stop_token& stop) { run(stop); }) {}

BoardSolver::~BoardSolver() {
    worker.request_stop();
    wake.notify_all();
}

std::uint64_t BoardSolver::solve(const models::SoundboardConfig& board,
                                 const models::StringConfig& strings) {
    std::uint64_t number = 0;
    {
        const std::scoped_lock lock(mutex);
        number = ++latest;
        pending = Request{.number = number, .board = board, .strings = strings};
        finished.reset(); // answers an older request now
        cancel.request_stop();
    }
    wake.notify_all();
    return number;
}

std::optional<SolvedBoard> BoardSolver::take() {
    const std::scoped_lock lock(mutex);
    return std::exchange(finished, std::nullopt);
}

void BoardSolver::run(const std::stop_token& stop) {
    while (true) {
        Request request;
        std::stop_source solving;
        {
            std::unique_lock lock(mutex);
            if (!wake.wait(lock, stop, [this] { return pending.has_value(); })) {
                return; // asked to stop
            }
            if (!pending.has_value()) {
                continue;
            }
            request = *pending;
            pending.reset();
            cancel = solving;
        }
        // Stopping the worker stops the solve in hand too.
        const std::stop_callback stopSolving(stop, [solving] mutable { solving.request_stop(); });
        const auto start = std::chrono::steady_clock::now();
        auto modes = models::solveBoardModes(request.board, request.strings, solving.get_token());
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
        const std::scoped_lock lock(mutex);
        if (request.number != latest || stop.stop_requested()) {
            continue; // overtaken (or stopped) while solving: the latest is pending
        }
        finished = SolvedBoard{
            .request = request.number,
            .modes =
                modes ? std::make_shared<const models::BoardModes>(std::move(*modes)) : nullptr,
            .seconds = took.count()};
    }
}

} // namespace pianolab::live
