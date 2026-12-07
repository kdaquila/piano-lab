#pragma once

#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/key_hearing.hpp>
#include <pianolab/models/soundboard.hpp>

#include <array>

/// What the player hears from the bench (step 6.5): two ears either side of a head, over the
/// keyboard, and how the board's sound reaches them.
///
/// **The head** is a rigid sphere, a textbook head with nothing measured from anyone: its radius
/// is an average adult's, and each ear sits at either end of the line across it, the left ear on
/// the bass side. Its shadow is Brown and Duda's (IEEE Trans. Speech and Audio Processing 6(5),
/// 1998), a gentle shelf that lifts the sound reaching an ear head-on by up to 6 dB at high
/// frequencies and cuts it from behind the head by up to 20, below about 1 kHz hardly at all. The
/// path from each point of the board to each ear, its length and its delay, is the ear's own.
///
/// **Where the head is** comes from the board's pose and fixed measurements of a seated player:
/// centred on middle C's strings, the ears level with a grand's board 0.55 m above it and 0.75 m in
/// front of the strings' front ends, or 0.7 m in front of an upright's, near its top (see
/// `listenerFor`). Other listening positions come with the room (milestone 9).
///
/// **The board radiates from both faces** (step 7.4): its modes' underside is heard round the rim
/// (`SoundboardConfig::rimDepth`), in opposite phase, which cancels much of the bass
/// (`makeBoardSound`). Above its modes, heard directly, only its face toward the player is heard:
/// the board shades its own underside there. The rim is only a longer way round: the case, its
/// shape and the lid aren't modelled (milestone 8).
namespace pianolab::models {

/// A point in front of the board: (x, y) in its plane, as `BoardPoint`, and z, how far in front
/// of its face toward the player, in metres.
struct ListeningPoint {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// The player's head.
struct Listener {
    ListeningPoint head;
    /// The ears, left then right: the head's centre less and plus its radius along x.
    std::array<ListeningPoint, 2> ears{};
    double radius = 0.0875; ///< m, an average adult head's (Brown and Duda's)
};

/// The player at the bench of the piano whose board is `board`, laid out as `layout` (see the top
/// of this file).
[[nodiscard]] Listener listenerFor(const SoundboardConfig& board, const SoundboardLayout& layout);

/// What a key on `bridge`, at `point` on the board (`ListeningPoint` z = 0), hears directly, for
/// `listener`; heard from `from` hertz up.
[[nodiscard]] KeyHearing keyHearing(const Listener& listener, BoardPoint point,
                                    const KeyBridge& bridge, double from, double boardMass,
                                    double boardArea, double level);

} // namespace pianolab::models
