#pragma once

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/hearing.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/sympathy.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

/// The board as you hear it (step 6.5): its modes ring, driven by every key's force on its
/// bridge, and each reaches the player's two ears.
///
/// Each of the board's modes below what's solved is a resonator, mass-normalised, whose modal
/// displacement q obeys q'' + eta omega q' + omega^2 q = sum over keys of phi_k F_k, phi_k its
/// shape at key k's bridge point and F_k the force the key's strings put there. Stepped a sample at
/// a time, each force sample is an impulse that starts it ringing exactly as the continuous one
/// would (its pole turns it, decay included). Its velocity at each point of the board is phi(x) q',
/// and what reaches an ear is the Rayleigh integral over the board's face, i omega rho0 / (2 pi)
/// times the sum of phi(x) e^(-ikR) / R dA, R from each patch of the board to the ear, each shaded
/// by the head (`headShadow`), less the same over its underside (step 7.4), which pushes the air
/// the other way: each patch's underside is heard round the rim, R the shortest way along the
/// board to a point of its edge, down the rim's depth below the board and back up outside it, and
/// from there straight to the ear. Where that way round is short against the wavelength the two
/// faces nearly cancel, as a dipole's do, so the bass's fundamentals are weaker than a board set in
/// a wall gives; a deeper rim cancels less. Both faces count fully, as the bare board's Kirchhoff
/// approximation has it; the rim is only a longer way round, and the case and the lid, which stand
/// in the underside's way too, come in milestone 8. Each mode's gain is worked out once at its own
/// frequency, where nearly all of its sound is. So each mode reaches each ear by one complex gain:
/// how loud, and how late.
///
/// Every partial of every string pushes on the modes, and each answers as it would: strongly near
/// its own frequency, faintly far from it. A strike's shove, whose weight is low, rings them: the
/// knock. Above what's solved, the board is statistical and has no modes of its own to ring:
/// there each string's partials are also heard directly (`heardDirectly`), the statistical
/// rest of the board's answer. The board's give to the strings, which
/// sets their decay and pitch, stays the strings' own (6.4); what it carries from one key's
/// strings to another's, sympathy (6.6), it works out alongside (`Sympathy`) and hands back to the
/// keys whose dampers are off (`engine_core::Carries`).
namespace pianolab::models {

/// The most modes the board rings with: a board whose solved modes are more (very close ribs)
/// rings with its lowest this many. The concert grand has 77.
inline constexpr std::size_t maxRingingModes = 512;

/// The most samples the keys render between two of the board's steps: what it gathers each key's
/// push over before ringing with all of it.
inline constexpr std::size_t boardBlock = engine_core::bodyBlock;

/// How long a change of what's heard (the level, the listener, the board) takes to fade in, so a
/// ringing piano never clicks.
inline constexpr double fadeSeconds = 0.02;

/// A high-pass filter for both ears: a fourth-order Butterworth, as two sections, each in the
/// transposed direct form II.
struct HighPass {
    /// Each section's b0, b1, b2, a1, a2 (a0 = 1); a section of 1, 0, 0, 0, 0 passes everything.
    std::array<std::array<double, 5>, 2> coeffs{
        {{1.0, 0.0, 0.0, 0.0, 0.0}, {1.0, 0.0, 0.0, 0.0, 0.0}}};
    /// Each ear's state, for each section.
    std::array<std::array<std::array<double, 2>, 2>, 2> state{};
};

/// The board's modes, ringing, and what's heard. Each array has room for `maxRingingModes`, so
/// `adopt` never allocates; the shapes have a row of that many per key, and the drive one per
/// sample of a stretch.
struct BoardSound {
    std::size_t modes = 0; ///< the board's own, padded to whole vector lanes with silent ones
    /// How many turn: more than `modes` while those of the last board, which the new one doesn't
    /// have, fade out. The state past it is silent.
    std::size_t turning = 0;
    std::vector<float> poleRe;
    std::vector<float> poleIm;
    /// Each mode's gain to each ear, in pascals: its displacement state (a point turning on its
    /// circle, its real part the sum of the impulses that set it ringing) as a pressure there.
    std::vector<float> leftRe;
    std::vector<float> leftIm;
    std::vector<float> rightRe;
    std::vector<float> rightIm;
    /// The gains that are fading out, while `fading`.
    std::vector<float> wasLeftRe;
    std::vector<float> wasLeftIm;
    std::vector<float> wasRightRe;
    std::vector<float> wasRightIm;
    /// Each key's push on each mode, per newton: its shape at the key's bridge point.
    std::vector<float> push;
    /// The running state.
    std::vector<float> re;
    std::vector<float> im;
    /// What the keys have pushed on each mode, sample by sample, since it last rang.
    std::vector<float> drive;
    /// What the keys send the ears directly only counts above the board's modes, which carry
    /// everything below them: a strike's shove, heard directly, would be heard twice.
    HighPass direct;
    /// What a pascal at an ear is as a sample, the piano's level; and the one fading out.
    float level = 1.0F;
    float wasLevel = 1.0F;
    /// Samples a change fades over, and how many are left of the current one.
    std::size_t fadeLength = 1;
    std::size_t fading = 0;
    /// Below this, as a sample, the board's sound has died away.
    float silence = 0.0F;
    /// True while any mode rings or the keys have pushed on it.
    bool ringing = false;
    /// The vector instructions it rings with (see `RenderConfig::vectorUnit`).
    engine_core::VectorUnit vectorUnit = engine_core::VectorUnit::Plain;
    /// Its motion at the bridge points, which moves the strings that are free (step 6.6).
    Sympathy sympathy;
};

/// The board solved as `modes`, heard by `listener` with its underside heard round a rim reaching
/// `rimDepth` mm below it (see `SoundboardConfig::rimDepth`), a pascal at an ear being `level` as a
/// sample, and silent below `silence`, at `sampleRate`. A board with no modes is silent: every key
/// is then heard directly. Setup code: allocates.
[[nodiscard]] BoardSound makeBoardSound(const BoardModes* modes, const KeyBridges& bridges,
                                        const Listener& listener, double rimDepth, double level,
                                        double silence, double sampleRate);

/// The board's mass (kg) and the area of its face (m^2), the spruce and its ribs.
struct BoardSize {
    double mass = 0.0;
    double area = 0.0;
};
/// `board`, laid out as `layout`; its spruce measured on the mesh `modes` were solved on, where
/// it thins toward the rim, or as of its middle's thickness with none.
[[nodiscard]] BoardSize boardSize(const SoundboardConfig& board, const SoundboardLayout& layout,
                                  const BoardModes* modes);

/// Key number `key`'s force on its bridge over a stretch: it drives each mode as its shape there
/// allows. Real-time safe.
void excite(BoardSound& board, std::size_t key, std::span<const float> force,
            engine_core::Stereo out) noexcept;

/// The same, with its force `aside`: what its partials heard directly push, which the board carries
/// to the other keys' strings (`Sympathy`) but doesn't ring with. Real-time safe.
void excite(BoardSound& board, std::size_t key, std::span<const float> force,
            std::span<const float> aside, engine_core::Stereo out) noexcept;

/// The modes ring over the stretch the keys have just pushed on. `out` holds what the keys sent
/// the ears directly over it, in pascals; the board adds its own sound, and makes the whole a
/// sample at the piano's level. Real-time safe.
void ring(BoardSound& board, engine_core::Stereo out) noexcept;

/// True when no mode rings and no change is fading in. (What it still moves the strings by, once
/// every key and its own sound have died away, can't make them heard.)
[[nodiscard]] bool isSilent(const BoardSound& board) noexcept;

/// Says which keys' strings are free to move (see `engine_core::Carries`). Real-time safe.
void listen(BoardSound& board, std::span<const bool> keys) noexcept;

/// The board's motion at key number `key`'s bridge point over the stretch about to be rendered,
/// from every other key (see `engine_core::Carries`). Real-time safe.
bool motion(const BoardSound& board, std::size_t key, std::span<float> into) noexcept;

/// `live` takes `fresh`'s settings and rings on. A new loss factor changes how each mode turns,
/// which its state carries through; a new level, listener or board fades in over `fadeSeconds`,
/// and the modes a new board doesn't have fade out. Real-time safe.
void adopt(BoardSound& live, const BoardSound& fresh) noexcept;

} // namespace pianolab::models
