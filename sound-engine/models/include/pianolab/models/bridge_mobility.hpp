#pragma once

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <array>

/// Each key's bridge point on the board (step 6.4), from the board's description, the strings'
/// lengths (which place the bridge points) and its solved modes.
namespace pianolab::models {

/// Every key's bridge point, A0 first.
using KeyBridges = std::array<KeyBridge, engine_core::keyCount>;

/// Each key's bridge point on the board `current` describes, its strings laid out by `strings`,
/// with `modes` solved (nothing for a board that couldn't be solved: then it's the plain plate
/// and its strips at every frequency). With modes, the board is the one they were solved for
/// (`BoardModes::board`), which `current` may have moved on from while a new one is solved; only
/// its loss factor, which doesn't change the modes, is `current`'s. A bridge point off the board
/// feels none of its modes.
[[nodiscard]] KeyBridges keyBridges(const SoundboardConfig& current, const StringConfig& strings,
                                    const BoardModes* modes);

} // namespace pianolab::models
