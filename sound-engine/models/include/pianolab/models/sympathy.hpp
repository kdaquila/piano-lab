#pragma once

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/string_key.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

/// The board carrying one key's strings' motion to another's (step 6.6): sympathetic strings.
///
/// Every key's strings push on the board, and the board moves every bridge point: a string whose
/// damper is off is moved at its far end, and its partials that the motion finds ring along. The
/// board answers within a few of its own cycles, far faster than a string's partial changes, so
/// at a partial's frequency it's a fixed complex gain from one bridge point to another, X(f): its
/// displacement at one per newton at the other, summed over the board's modes, the solved ones and
/// the stand-ins above them (`KeyBridge::diffuse`), up to `sympathyTop`. So the board is left out:
/// each partial of each key is pushed directly by the other keys' partials near its frequency,
/// each through X at the bridge points of the two keys, X_rs, which is the same both ways
/// (reciprocity). It is how a key's own strings couple through their bridge (Weinreich, "Coupled
/// piano strings", JASA 62(6), 1977), between keys. A string's own push through the board is its
/// decay and pitch already (6.4), worked out over the same modes (see `unison`), so the strings and
/// the board only ever lose energy together; a partial that rings as one with a board mode is left
/// out
/// (`Unison::ringsWithBoard`).
///
/// It's worked out once a stretch (`engine_core::keyStretch`): each key's modes as the stretch
/// starts (`share`), each carried on over the stretch at its own pace, push on each free key's
/// partials (`listen`). Over a stretch, a sender a little off a partial's frequency drifts from it
/// by under half a radian, which `sympathyReach` keeps it to, so what it pushes is a slow curve in
/// the partial's own turning, three terms of which are handed to the key (`StringKey`'s drive): A +
/// B t + C t^2, t the samples since the stretch began. Further off, a sender's push on a partial
/// turns against it and is mostly lost; that's left out.
namespace pianolab::models {

/// The most pairs of partials one key pushes another's through: room enough for a full piano.
inline constexpr std::size_t maxCouplings = std::size_t{1} << 16U;

/// How far off a partial's frequency another key's may be and still push it, as a share of the
/// sample rate: the drift over a stretch, 2 pi df `keyStretch` / rate, kept to half a radian.
inline constexpr double sympathyReach =
    0.5 / (2.0 * std::numbers::pi * static_cast<double>(engine_core::keyStretch));

/// One key's partial pushing another's: which key and which partial, and how hard, as a share of
/// each of the partial's unison modes' state a sample (see `StringKey`'s drive).
struct Coupling {
    std::uint16_t key = 0;
    std::uint16_t partial = 0;
    float re = 0.0F;
    float im = 0.0F;
};

/// The keys' partials pushing one another. Each array has room for the most there may be, so
/// `adopt` never allocates.
struct Sympathy {
    /// Partial n of key r is pushed by the couplings from `first[r maxModes + n]` up to the next.
    std::vector<std::uint32_t> first;
    std::vector<Coupling> couplings;
    /// Each key's partials that take part, and its strings.
    std::array<std::size_t, engine_core::keyCount> partials{};
    std::array<std::size_t, engine_core::keyCount> strings{};
    /// Each key's unison modes' turn over a sample, and their decay over one while it's held and
    /// once it's released (`maxKeyModes` a key).
    std::vector<float> turn;
    std::vector<float> held;
    std::vector<float> let;
    /// Each key's partials' shared motion's turn and decay over a sample (`maxModes` a key).
    std::vector<float> sharedTurn;
    std::vector<float> sharedDecay;
    /// Each key's unison modes as the stretch starts (`share`), and whether it's sounding, and
    /// released.
    std::vector<float> re;
    std::vector<float> im;
    std::array<bool, engine_core::keyCount> sounding{};
    std::array<bool, engine_core::keyCount> released{};
    /// Which keys' strings are free to move, and what the others push on each one's partials over
    /// the stretch: `driveTerms` floats a partial, `maxModes` a key, and whether any is pushed.
    std::array<bool, engine_core::keyCount> listening{};
    std::vector<float> drive;
    std::array<bool, engine_core::keyCount> driven{};
};

/// The keys `keys` (each key's, A0 first; none where it isn't a string key) pushing one another
/// through the board at their bridge points `bridges`, at `sampleRate`. Setup code: allocates.
[[nodiscard]] Sympathy makeSympathy(std::span<const StringKey* const> keys,
                                    const KeyBridges& bridges, double sampleRate);

/// Takes key number `index`'s modes as the stretch starts. Real-time safe.
void share(Sympathy& sympathy, std::size_t index, const StringKey& key) noexcept;

/// Works out what the keys shared push on the partials of each key `keys` says is free, over the
/// stretch. Real-time safe.
void listen(Sympathy& sympathy, std::span<const bool> keys) noexcept;

/// What the other keys push on key number `index`'s partials over the stretch (see
/// `StringKey`'s drive); empty where nothing does. Real-time safe.
[[nodiscard]] std::span<const float> motion(const Sympathy& sympathy, std::size_t index) noexcept;

/// `live` takes `fresh`'s couplings. Real-time safe.
void adopt(Sympathy& live, const Sympathy& fresh) noexcept;

} // namespace pianolab::models
