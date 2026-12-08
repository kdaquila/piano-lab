#pragma once

#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/key_hearing.hpp>
#include <pianolab/models/soundboard.hpp>

#include <array>
#include <cstddef>
#include <vector>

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
/// shape isn't modelled (milestone 8; step 8.1 tried the whole edge and kept the shortest way).
///
/// **A grand's lid** (step 8.2), open on its stick, reflects the board's sound: see `Lid`.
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

/// A grand's lid, open (step 8.2): a flat plate over the board's outline, hinged along the spine
/// (x = 0) `height` above the board, raised `angle` toward the treble side. It reflects what the
/// board's face toward it sends: each point of the board is heard a second time, from its mirror
/// image in the lid's plane, where that way meets the lid inside its outline (and fainter near and
/// beyond its edges, see `lidReach`). The lid's own shade over the direct way, and a closed lid,
/// aren't modelled.
///
/// Sources: the sticks hold it at about 35 degrees (the full stick) and 7 (the short), "Classical
/// Recording: A Practical Guide in the Decca Tradition" (Routledge), ch. 5, "The Piano"; a grand's
/// lid is hinged along its spine. The height of its hinge above the board, 0.2 m, is our estimate
/// from a grand's case: about 1 m to the closed lid's top, the keys about 0.72 m up, and the board
/// a little below them. Each reflection keeps its delay but not the edge's own phase shift: only
/// how much of it comes back (`lidReach`).
struct Lid {
    bool open = false;
    double height = 0.0; ///< m, the hinge above the board
    double angle = 0.0;  ///< radians, from the board's plane
    /// m: the board's outline, which the lid covers when closed (`SoundboardLayout::outline`).
    std::vector<BoardPoint> outline;
};

/// The hinge's height above the board, and each setting's angle in degrees (see `Lid`).
inline constexpr double lidHeight = 0.2;
inline constexpr std::array<double, 3> lidAngles{0.0, 7.0, 35.0};

/// The lid of the piano whose board is `board`, laid out as `layout`: closed (not open) when it's
/// off or the board is an upright's.
[[nodiscard]] Lid lidFor(const SoundboardConfig& board, const SoundboardLayout& layout);

/// One way a point of the board reaches an ear off the lid.
struct LidReflection {
    /// m, from the board to the lid and on to the ear; 0 when there's no such way (the lid isn't
    /// open, the ear is above its plane, or, below the board's plane, the case is in the way:
    /// the way crosses that plane inside the board's outline).
    double length = 0.0;
    /// How far inside the lid's outline the way meets it (negative outside), as the edge's Fresnel
    /// parameter per square root of hertz: nu = `fresnel` sqrt(f).
    double fresnel = 0.0;
    ListeningPoint at; ///< where it meets the lid, for the head's shadow
};

/// How `point` on the board reaches `ear` off `lid`.
[[nodiscard]] LidReflection reflectionOf(const Lid& lid, BoardPoint point,
                                         const ListeningPoint& ear);

/// Where the straight way from `point` on the board to `to` passes through the open lid, as the
/// Fresnel parameter of how far inside its outline it crosses, per square root of hertz (negative
/// outside); NaN when the way doesn't reach the lid's plane. What gets past is
/// `lidReach(-fresnel, f)`: a half at the lid's edge, less and less inside it.
[[nodiscard]] double lidShade(const Lid& lid, BoardPoint point, const ListeningPoint& to);

/// The cosine of the direction from `listener`'s head to `from` with ear `ear`'s own axis (0 left,
/// 1 right), for the head's shadow.
[[nodiscard]] double facingOf(const Listener& listener, std::size_t ear,
                              const ListeningPoint& from);

/// The player at the bench of the piano whose board is `board`, laid out as `layout` (see the top
/// of this file).
[[nodiscard]] Listener listenerFor(const SoundboardConfig& board, const SoundboardLayout& layout);

/// What a key on `bridge`, at `point` on the board (`ListeningPoint` z = 0), hears directly, for
/// `listener`, and off `lid`; heard from `from` hertz up.
[[nodiscard]] KeyHearing keyHearing(const Listener& listener, const Lid& lid, BoardPoint point,
                                    const KeyBridge& bridge, double from, double boardMass,
                                    double boardArea, double level);

} // namespace pianolab::models
