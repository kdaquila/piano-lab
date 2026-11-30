#include <pianolab/live/problems.hpp>
#include <pianolab/logging/log.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace pianolab::live {

std::vector<Problem> allProblems(const ProblemBoard& board) {
    std::vector<Problem> all;
    for (const auto& problems : board.bySource) {
        all.insert(all.end(), problems.begin(), problems.end());
    }
    std::ranges::stable_sort(all, [](const Problem& a, const Problem& b) {
        return a.level > b.level; // the most serious first
    });
    return all;
}

ProblemNews reportProblems(ProblemBoard& board, ProblemSource source, std::vector<Problem> now) {
    auto& before = board.bySource.at(static_cast<std::size_t>(source));
    ProblemNews news;
    for (const auto& problem : now) {
        const bool known = std::ranges::find(before, problem) != before.end() ||
                           std::ranges::find(news.begun, problem) != news.begun.end();
        if (!known) {
            news.begun.push_back(problem);
        }
    }
    const auto old = allProblems(board);
    before = std::move(now);
    if (auto all = allProblems(board); all != old) {
        news.all = std::move(all);
    }
    return news;
}

} // namespace pianolab::live
