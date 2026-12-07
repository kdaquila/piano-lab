#pragma once

#include <pianolab/models/key_bridge.hpp>

#include <array>
#include <complex>
#include <limits>

/// How a key's partials above the board's modes reach the player's ears, straight from its bridge
/// point (step 6.5; see hearing.hpp for the player, and board_sound.hpp for the board's modes).
namespace pianolab::models {

/// The air at room temperature.
inline constexpr double airDensity = 1.2;   ///< kg/m^3
inline constexpr double soundSpeed = 343.0; ///< m/s

/// The head's shadow at `frequency` hertz on sound arriving at an ear from a direction whose
/// cosine with the ear's own axis (outward from the head) is `facing`: Brown and Duda's one-pole,
/// one-zero filter, as a complex gain in the exp(i omega t) convention.
[[nodiscard]] std::complex<double> headShadow(double frequency, double facing,
                                              double radius) noexcept;

/// How a key's partials above the board's modes reach the ears: straight from its bridge point,
/// by the board's give there and how its sound spreads (see `heardDirectly`).
struct KeyHearing {
    /// Hz: partials at or above it are heard directly as well as pushing on the board's modes,
    /// which every partial does (`BoardSound`). Infinity: none is heard directly.
    double from = std::numeric_limits<double>::infinity();
    /// For each ear, left then right: how far it is from the bridge point, in metres, and the
    /// head's shadow there (the cosine of the bridge point's direction with the ear's axis).
    std::array<double, 2> distance{1.0, 1.0};
    std::array<double, 2> facing{0.0, 0.0};
    double headRadius = 0.0875;
    /// The board's spruce at the bridge point, its mass per area (kg/m^2) and its waves' rigidity
    /// along the grain, sqrt(D1 / rho h) (m^2/s), which sets its coincidence frequency.
    double surfaceMass = 0.0;
    double rigidity = 0.0;
    /// The whole board's mass (kg), over which a partial's energy spreads.
    double boardMass = 0.0;
    double boardArea = 0.0; ///< m^2, one face
    /// What a pascal at an ear is, as a sample (`string.gain` over the full-scale pressure). The
    /// body makes the key's sound a sample (`BoardSound`); this only sets when it's silent.
    double level = 1.0;
    /// About how loud, as a sample, a newton on the bridge is heard: what the key's silence
    /// threshold is measured against.
    double perNewton = 1.0;
};

/// The pressure, in pascals at each ear (left, right), that a force on the bridge of one newton
/// at `frequency` hertz makes there, heard directly: a real gain for each.
///
/// The board above its modes is statistical, so only how much reaches each ear is worked out, not
/// its phase. The force puts power into the board as the real part of its mobility at the bridge
/// point says (`bridge`). Two things radiate it:
/// - **Around the bridge point:** a point force on a plate pushes the air nearby as a mass would,
///   F / (i omega m''), wherever the plate's own waves are too short to radiate; integrating the
///   Rayleigh integral's power over the wavenumbers that reach the air gives rho0 F^2 /
///   (4 pi c0 m''^2), the same at every frequency (for a force of amplitude F).
/// - **The whole board, above its coincidence frequency,** c0^2 / (2 pi rigidity), where its waves
///   along the grain outrun sound and radiate freely: with the energy the force puts in spread over
///   the board and lost at its loss factor, it radiates rho0 c0 sigma per unit of its face's mean
///   square velocity, sigma = 1 / sqrt(1 - fc / f), a free bending wave's radiation into the air.
///   Below it, as a free bending wave, it hardly radiates; its edges' radiation is left out.
/// The power spreads over a half-sphere to each ear, as from a point at the bridge, and the head
/// shades it.
[[nodiscard]] std::array<double, 2>
heardDirectly(const KeyHearing& hearing, const KeyBridge& bridge, double frequency) noexcept;

} // namespace pianolab::models
