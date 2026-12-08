#pragma once

#include <cstddef>
#include <cstdint>

/// The fixed draws that make each key's unison its own (step 9.1): how its strings are tuned
/// apart and how its hammer meets them.
namespace pianolab::models::detail {

/// What a draw is for, so the tuning's and the hammer's are independent.
enum class UnisonDraw : std::uint8_t { Tuning = 1, Strike = 2 };

/// A number spread evenly between -1 and 1, the same every time for MIDI `note`'s string `index`
/// and `what`: SplitMix64 (Steele, Lea and Flood, "Fast splittable pseudorandom number
/// generators", OOPSLA 2014) of the three packed together, its top 53 bits as a fraction.
[[nodiscard]] constexpr double unisonDraw(int note, std::size_t index, UnisonDraw what) noexcept {
    std::uint64_t z = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(note)) << 16U) |
                      (static_cast<std::uint64_t>(index) << 8U) | static_cast<std::uint64_t>(what);
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    z ^= z >> 31U;
    constexpr double unit = 1.0 / 9007199254740992.0; // 2^-53
    return (2.0 * static_cast<double>(z >> 11U) * unit) - 1.0;
}

} // namespace pianolab::models::detail
