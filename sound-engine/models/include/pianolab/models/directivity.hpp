#pragma once

#include <pianolab/models/hearing.hpp>
#include <pianolab/models/soundboard_modes.hpp>

#include <array>
#include <vector>

/// Where the piano's sound goes (step 8.3): how strongly the board, round its rim and off its lid,
/// sends each octave band in each direction, far from it, and how much it sends in all. What the
/// room (milestone 9) is fed from; the player's ears have their own ways (hearing.hpp).
///
/// The same ways as the ears hear (`makeBoardSound`, `heardDirectly`), to a point 20 m out:
/// - **Below the board's highest solved mode,** each mode ringing alone, at a modal velocity of
///   1 m/s, and the band's modes added as powers. Each patch of the board radiates as the Rayleigh
///   integral has it, both faces: the face toward the point straight to it (shaded by the lid
///   where the way passes through it), the other face round the rim in opposite phase, and its top
///   face again off the open lid (below the board's plane only where the way misses the case).
/// - **Above it,** where the board is statistical, each patch alone at 1 m/s, its ways added as
///   powers: the top face reaches only above the board and off the lid, the underside only below.
///
/// The directions: every 10 degrees round, and up and down the middles of ten bands 18 degrees
/// wide, which tile the sphere; the power sums them by their cells' solid angles. The power is per
/// unit of motion, so it compares directions and lids, not the modal bands with the statistical.
namespace pianolab::models {

/// The octave bands' middles, in hertz.
inline constexpr std::array<double, 8> directivityBands{63.0,   125.0,  250.0,  500.0,
                                                        1000.0, 2000.0, 4000.0, 8000.0};

/// How far out the directions are looked from, in metres: far, against the board's size.
inline constexpr double directivityDistance = 20.0;

/// The piano's directivity.
struct Directivity {
    /// Degrees round the vertical: 0 toward the treble side (+x), 90 toward the tail (+y), 180
    /// toward the spine, 270 toward the player.
    std::vector<double> azimuths;
    /// Degrees up from the board's plane (negative below it).
    std::vector<double> elevations;
    /// For each band (`directivityBands`), each direction's level against the band's average over
    /// every direction, in dB: [band][elevation * azimuths + azimuth]. Negative infinity where
    /// nothing reaches.
    std::vector<std::vector<double>> index;
    /// For each band, the power sent out over every direction, in watts, for the excitation above.
    std::vector<double> power;
};

/// The directivity of the board solved as `modes`, its underside heard round a rim reaching
/// `rimDepth` mm below it, with `lid` (see the top of this file). Setup code: allocates, and takes
/// a few seconds.
[[nodiscard]] Directivity directivityOf(const BoardModes& modes, const Lid& lid, double rimDepth);

} // namespace pianolab::models
