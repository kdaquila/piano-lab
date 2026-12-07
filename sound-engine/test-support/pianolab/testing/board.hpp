#pragma once

#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <optional>
#include <stdexcept>
#include <utility>

/// The built-in board's modes, for the engine's tests and its benchmark: solving takes seconds,
/// so each program solves it once. A test that changes the strings' lengths keeps these modes and
/// moves its bridge points on them, as the audio service does while a new board is solved.
namespace pianolab::testing {

/// The built-in piano's board (the concert grand's), solved with its own strings.
inline const models::BoardModes& builtInBoard() {
    static const models::BoardModes modes = [] {
        auto solved = models::solveBoardModes(models::SoundboardConfig{}, models::StringConfig{});
        if (!solved) {
            throw std::logic_error("the built-in board can't be solved");
        }
        return *std::move(solved);
    }();
    return modes;
}

/// Each key's bridge point on the built-in board, its strings laid out by `strings`.
inline models::KeyBridges builtInBridges(const models::StringConfig& strings = {}) {
    return models::keyBridges(models::SoundboardConfig{}, strings, &builtInBoard());
}

} // namespace pianolab::testing
