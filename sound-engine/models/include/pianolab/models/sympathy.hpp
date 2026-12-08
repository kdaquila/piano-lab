#pragma once

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/sympathy_path.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

/// The board carrying one key's strings' motion to another's (step 6.6): sympathetic strings.
///
/// Every key's strings push on the board (`BoardSound`), and the board moves every bridge point:
/// a string whose damper is off is moved at its far end, and its partials that the motion finds
/// ring along. Here the board's motion at each free key's bridge point is worked out from what
/// every other key puts on it, and handed to the keys (`engine_core::Carries`).
///
/// It's the board's modes again, below what's solved, and above it the stand-in modes that make
/// it a diffuse field (`KeyBridge::diffuse`), up to `sympathyTop`, all worked out a stride of
/// samples apart (`sympathy_path.hpp`). A string's own push on the board is already in its decay
/// and pitch (6.4), so each key is moved only by the others: on the solved modes, each key's own
/// share is followed beside the whole and taken out of it, exactly; on the stand-in modes, which
/// answer within a few milliseconds, the key takes its own share back out itself, as their steady
/// answer to each of its unison modes, at that mode's own pace (`StringKey`). So that the strings
/// and the board only ever lose energy together, a string's decay takes the board's mobility as
/// the sum over these same modes, and a partial that rings as one with a board mode isn't moved
/// at all (`Unison::ringsWithBoard`).
namespace pianolab::models {

/// The most modes the board's motion is worked out on: its solved ones, as many as it rings
/// with, and the stand-ins above them.
inline constexpr std::size_t maxSympathyModes = 1024;
/// Of those, the most solved ones it follows each key's share of.
inline constexpr std::size_t maxSympathySolved = 512;

/// How many samples of each key's motion are kept: a power of two over the delay and a stretch.
inline constexpr std::size_t motionKept = 2048;

/// The board's motion at the bridge points. Each array has room for the most there may be, so
/// `adopt` never allocates.
struct Sympathy {
    /// Samples between two of the times it's worked out (`sympathyStride`).
    std::size_t stride = 1;
    /// The modes, padded to whole vector lanes with silent ones, and how many of the first are
    /// the board's solved ones.
    std::size_t modes = 0;
    std::size_t solved = 0;
    /// Each mode's turn over a stride.
    std::vector<float> poleRe;
    std::vector<float> poleIm;
    /// Each key's push on each mode, per newton of its smoothed force, over a stride: its shape
    /// at the key's bridge point times the stride (`maxSympathyModes` a key).
    std::vector<float> push;
    /// How far each mode's state moves each key's bridge point, in metres: its shape there over
    /// its modal mass's frequency (`maxSympathyModes` a key).
    std::vector<float> sense;
    /// The modes' states, which sum the pushes (as `BoardSound`'s).
    std::vector<float> re;
    std::vector<float> im;
    /// Each key's own share of the solved modes' states (`maxSympathySolved` a key), and which
    /// keys have one.
    std::vector<float> ownRe;
    std::vector<float> ownIm;
    std::array<bool, engine_core::keyCount> owning{};
    /// The smoothing (`sympathySections`) and each key's state in it, and which are still
    /// settling.
    std::array<Section, 3> sections{};
    std::array<std::array<std::array<float, 2>, 3>, engine_core::keyCount> smoothing{};
    std::array<bool, engine_core::keyCount> smoothed{};
    /// Each key's smoothed force at the strides of the stretch being rung (`maxTaken` a key), and
    /// whether it pushed on the board over it.
    std::vector<float> taken;
    std::array<bool, engine_core::keyCount> pushed{};
    /// Which keys' strings are free to move (`listen`).
    std::array<bool, engine_core::keyCount> listening{};
    /// Samples rung so far.
    std::size_t clock = 0;
    /// Each key's motion, sample by sample, the last `motionKept` (`motionKept` a key), and its
    /// motion at the last stride.
    std::vector<float> motion;
    std::array<float, engine_core::keyCount> last{};
    /// True while any mode moves or any key pushes; the loudest the modes have been since.
    bool ringing = false;
    float peak = 0.0F;
};

/// The most strides in a body's block.
inline constexpr std::size_t maxTaken = engine_core::bodyBlock + 1;

/// The board's motion at the bridge points `bridges`, at `sampleRate`. Setup code: allocates.
[[nodiscard]] Sympathy makeSympathy(const KeyBridges& bridges, double sampleRate);

/// Key number `key`'s force on the board over the stretch about to be rung, and its force `aside`
/// (none, or as long), which only the strings feel. Real-time safe.
void take(Sympathy& sympathy, std::size_t key, std::span<const float> force,
          std::span<const float> aside) noexcept;

/// Works out the board's motion over the next `length` samples (at most a body's block), from the
/// forces taken. Real-time safe.
void carry(Sympathy& sympathy, std::size_t length) noexcept;

/// Says which keys' strings are free to move (see `engine_core::Carries`). Real-time safe.
void listen(Sympathy& sympathy, std::span<const bool> keys) noexcept;

/// Fills `into` with the board's motion at key number `key`, `sympathyDelay` samples late (see
/// `engine_core::Carries`). Real-time safe.
bool motion(const Sympathy& sympathy, std::size_t key, std::span<float> into) noexcept;

/// True when no mode moves and no key's force is still settling.
[[nodiscard]] bool isQuiet(const Sympathy& sympathy) noexcept;

/// `live` takes `fresh`'s board: the same modes carry on; a different board starts still.
/// Real-time safe.
void adopt(Sympathy& live, const Sympathy& fresh) noexcept;

} // namespace pianolab::models
