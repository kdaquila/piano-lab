#pragma once

#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <stop_token>
#include <vector>

/// The soundboard's modes (step 6.3), solved from its description: the board meshed, and its
/// modes found by finite elements (fem/), up to the frequency above which its ribs trap waves
/// between them and the board is no longer best described mode by mode (Boutillon and Ege, J.
/// Sound Vib. 2013, arXiv:1212.3068), or to `highestSolved` if that's lower. Taking seconds, so
/// never on the audio thread.
///
/// The board is a plate of spruce, its grain across the ribs, thinning from `thickness` in the
/// middle to `edgeThickness` at the rim, clamped where it's glued to the rim (as the board's
/// finite-element models are: Ege, Boutillon and Rébillat, J. Sound Vib. 2013, arXiv:1212.2323).
/// The ribs are spruce glued underneath, their grain along them, as tall end to end; the
/// bridges are beech glued on top, their grain along them, through the keys' bridge points.
namespace pianolab::models {

/// The highest frequency solved, in Hz, whatever the board. A real board's rib cutoff is about
/// 1 to 1.5 kHz; closer ribs raise it (as the square of 1 / spacing), and the solve's cost with it,
/// far faster than the modes add: a concert grand's board takes 3 s to 1.5 kHz, 10 s to 2.2 kHz and
/// a minute to 3.5 kHz. So the modes stop here, and a board with closer ribs is solved this far.
inline constexpr double highestSolved = 2000.0;

/// The board's modes.
struct BoardModes {
    /// Hz: the rib cutoff, where a bending wave along the grain is half a wavelength between
    /// neighbouring ribs (Boutillon and Ege).
    double cutoff = 0.0;
    /// Hz: the frequency the modes are solved up to: the cutoff, or `highestSolved` if lower.
    double upTo = 0.0;
    std::vector<double> frequencies; ///< Hz, lowest first
    /// The mesh's nodes (metres, the board's plane) and its elements' four nodes each.
    std::vector<BoardPoint> nodes;
    std::vector<std::array<std::size_t, 4>> elements;
    /// Each mode's deflection at each node, mass-normalised (0 where the board's edge is clamped).
    std::vector<std::vector<double>> shapes;
    /// Each mode's share of its motion in the rim (step 9.4), its kinetic energy there over all
    /// of it: 0 for each with the board's edge clamped.
    std::vector<double> rimShares;
    /// Metres: the farthest any part of the board lies from its rim, which sets how it thins.
    double deepest = 0.0;
    /// The board they were solved for. The strings meet it where its design lays them out
    /// (`keyBridges`), whatever the board's settings are by now: a new board is heard once it's
    /// solved, and until then the piano plays on this one.
    SoundboardConfig board;
};

/// Mode `m`'s loss factor, as `board`'s settings now give it: the board's and the rim's, by the
/// share of its motion in each.
[[nodiscard]] double modeLoss(const SoundboardConfig& board, const BoardModes& modes,
                              std::size_t m) noexcept;

/// The rib cutoff of `board` (see `BoardModes::cutoff`), in Hz.
[[nodiscard]] double ribCutoff(const SoundboardConfig& board);

/// The board's modes, from its design and the strings' lengths (which place the bridges).
/// Nothing when it can't be solved (its outline crosses itself, or it has no inside), or when
/// `stop` is asked to stop while solving.
[[nodiscard]] std::optional<BoardModes> solveBoardModes(const SoundboardConfig& board,
                                                        const StringConfig& strings,
                                                        const std::stop_token& stop = {});

} // namespace pianolab::models
