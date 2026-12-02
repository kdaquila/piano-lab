#pragma once

#include <cstddef>
#include <optional>

/// The keys of a standard 88-key piano, by MIDI note number.
namespace pianolab::engine_core {

/// Number of keys on a standard piano.
inline constexpr std::size_t keyCount = 88;
/// MIDI note number of the lowest key (A0).
inline constexpr int lowestNote = 21;
/// MIDI note number of the highest key (C8).
inline constexpr int highestNote = lowestNote + static_cast<int>(keyCount) - 1;

/// The key index for a MIDI note (0 = A0, 87 = C8), or nothing if the note is off the keyboard.
[[nodiscard]] constexpr std::optional<std::size_t> keyIndex(int note) noexcept {
    if (note < lowestNote || note > highestNote) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(note - lowestNote);
}

} // namespace pianolab::engine_core
