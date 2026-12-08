#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_config.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pianolab::engine_core {

/// Two channels of the same length, the listener's left and right.
struct Stereo {
    std::span<float> left;
    std::span<float> right;

    [[nodiscard]] std::size_t size() const noexcept { return left.size(); }
    /// The `count` samples from `offset` on, of both channels.
    [[nodiscard]] Stereo subspan(std::size_t offset, std::size_t count) const noexcept {
        return {.left = left.subspan(offset, count), .right = right.subspan(offset, count)};
    }
    [[nodiscard]] Stereo subspan(std::size_t offset) const noexcept {
        return {.left = left.subspan(offset), .right = right.subspan(offset)};
    }
};

/// Where a key's sound goes as it's rendered: `body`, the force it puts on what it's built into
/// (a piano's soundboard), which the keyboard's body turns into sound; and `heard`, what of it
/// reaches the listener directly. All three spans have the same length. Where the body carries
/// the keys' motion (`Carries`), `aside`, the same length again, takes the force of what's heard
/// directly instead of through the body: the body carries it to the other keys, but doesn't ring
/// with it, so it isn't heard twice. And what comes back:
/// `bridge`, how far the body moves the key's strings' far end over the stretch, in metres, from
/// what the other keys put on it (see `Carries`), the same length again; empty where nothing
/// does.
struct KeySound {
    std::span<float> body;
    Stereo heard;
    std::span<const float> bridge{};
    std::span<float> aside{};
};

/// What a key model must provide: a copyable value plus five functions, found by argument-
/// dependent lookup in the model's namespace. Each takes the current key and returns the new one
/// (state in, state out); `renderAdd` also adds the key's sound into `out`. `release` lets the
/// damper fall on the string and `lift` takes it off again without striking (the sustain pedal
/// going down); both are applied whether or not they change anything.
///
/// Real-time rules: none of these may allocate, lock, block or do I/O, and all are noexcept.
template <typename K>
concept KeyModel = std::copyable<K> && requires(const K& key, float velocity, KeySound out) {
    { strike(key, velocity) } noexcept -> std::same_as<K>;
    { release(key) } noexcept -> std::same_as<K>;
    { lift(key) } noexcept -> std::same_as<K>;
    { renderAdd(key, out) } noexcept -> std::same_as<K>;
    { isSilent(key) } noexcept -> std::same_as<bool>;
};

/// The most samples a body takes at once: the keys render a whole stretch (up to `keyStretch`),
/// and their forces go to the body this many samples at a time.
inline constexpr std::size_t bodyBlock = 64;

/// The most samples a key renders at once, however long the block: what the body hands back to
/// the keys (`Carries`) comes `keyStretch` + `bodyBlock` samples late, whatever the block size,
/// so the sound doesn't depend on it.
inline constexpr std::size_t keyStretch = 512;

/// What the keys are built into, which turns the force each puts on it into what's heard (a
/// piano's soundboard): `excite(body, key, force, out)` takes key number `key`'s force over a
/// stretch of samples, after the key has rendered it. Once every key has, `out` holds what they
/// sent the listener directly over the stretch, and `ring(body, out)` makes it everything heard
/// there: the body's own sound added, and the whole at the instrument's level. `adopt(live,
/// fresh)` gives a ringing body new settings in place, as a key model's `adopt` does (see
/// `AdoptsSettings`). A stretch is at most `bodyBlock` samples.
///
/// Real-time rules as for a key model.
template <typename B>
concept Body = std::copyable<B> && requires(B& body, const B& fixed, std::size_t key,
                                            std::span<const float> force, Stereo out) {
    { excite(body, key, force, out) } noexcept;
    { ring(body, out) } noexcept;
    { isSilent(fixed) } noexcept -> std::same_as<bool>;
    { adopt(body, fixed) } noexcept;
};

/// A key that can be moved by its body as well as push on it (step 6.6): `undamped(key)` is true
/// while nothing stops its strings (its damper is off), so the body's motion sets them ringing;
/// `stirred(key, bridge)` is true when `bridge`, the body's motion at it over a stretch, could
/// make it heard. A silent key that's stirred is rendered, and wakes.
template <typename K>
concept Listens = KeyModel<K> && requires(const K& key, std::span<const float> bridge) {
    { undamped(key) } noexcept -> std::same_as<bool>;
    { stirred(key, bridge) } noexcept -> std::same_as<bool>;
};

/// A body that moves the keys it's built into (step 6.6): `excite(body, key, force, aside, out)`
/// takes key number `key`'s force as `excite` does, and its force `aside` (see `KeySound`), which
/// it only carries to the other keys; `listen(body, keys)` says which keys'
/// strings are free to move, so the body works out its motion only at those; `motion(body, key,
/// into)` fills `into` with its motion at key number `key` over the stretch about to be
/// rendered, from what every other key put on it, `keyStretch` + `bodyBlock` samples late, and
/// says whether any of it isn't 0. Real-time rules as for a key model.
template <typename B>
concept Carries = Body<B> && requires(B& body, const B& fixed, std::size_t key,
                                      std::span<const float> force, Stereo out,
                                      std::span<float> into, std::span<const bool> keys) {
    { excite(body, key, force, force, out) } noexcept;
    { listen(body, keys) } noexcept;
    { motion(fixed, key, into) } noexcept -> std::same_as<bool>;
};

/// A body that is only the place the keys push on: what's heard of each key is its force there, in
/// both channels, as it is, added to what the key sends the listener directly. A string's own
/// sound, measured at its bridge, as the tests of a string model hear it.
struct AtTheBridge {};

inline void excite(AtTheBridge& /*body*/, std::size_t /*key*/, std::span<const float> force,
                   Stereo out) noexcept {
    for (std::size_t i = 0; i < force.size(); ++i) {
        out.left[i] += force[i];
        out.right[i] += force[i];
    }
}

inline void ring(AtTheBridge& /*body*/, Stereo /*out*/) noexcept {}

[[nodiscard]] inline bool isSilent(const AtTheBridge& /*body*/) noexcept {
    return true;
}

inline void adopt(AtTheBridge& /*live*/, const AtTheBridge& /*fresh*/) noexcept {}

/// The 88 key models, kept on the heap: a key with many modes is kilobytes, so a whole keyboard
/// is far too big for a thread's stack, least of all an audio driver's. A value type otherwise:
/// copying copies every key (allocating only when this one has no storage yet), and moving hands
/// the storage over without allocating or freeing.
///
/// A moved-from `KeyArray` may only be assigned to or destroyed.
template <KeyModel K> class KeyArray {
public:
    KeyArray() : keys(std::make_unique<std::array<K, keyCount>>()) {}
    KeyArray(const KeyArray& other)
        : keys(std::make_unique<std::array<K, keyCount>>(*other.keys)) {}
    KeyArray(KeyArray&& other) noexcept = default;
    KeyArray& operator=(const KeyArray& other) {
        if (this != &other) {
            if (keys) {
                *keys = *other.keys; // in place: no allocation
            } else {
                keys = std::make_unique<std::array<K, keyCount>>(*other.keys);
            }
        }
        return *this;
    }
    KeyArray& operator=(KeyArray&& other) noexcept = default;
    ~KeyArray() = default;

    [[nodiscard]] K& operator[](std::size_t index) noexcept { return (*keys)[index]; }
    [[nodiscard]] const K& operator[](std::size_t index) const noexcept { return (*keys)[index]; }
    /// Bounds-checked access; throws `std::out_of_range` past the last key.
    [[nodiscard]] K& at(std::size_t index) { return keys->at(index); }
    [[nodiscard]] const K& at(std::size_t index) const { return keys->at(index); }
    [[nodiscard]] auto begin() noexcept { return keys->begin(); }
    [[nodiscard]] auto end() noexcept { return keys->end(); }
    [[nodiscard]] auto begin() const noexcept { return std::as_const(*keys).begin(); }
    [[nodiscard]] auto end() const noexcept { return std::as_const(*keys).end(); }
    [[nodiscard]] static constexpr std::size_t size() noexcept { return keyCount; }

private:
    std::unique_ptr<std::array<K, keyCount>> keys;
};

/// All 88 keys, each holding its model for the life of the engine, the body they're built into,
/// and what went wrong so far.
///
/// There is no voice pool and no voice stealing: re-striking a key excites the same model again,
/// as on a real piano. Make one with `makeKeyboard`. Its keys are on the heap (see `KeyArray`), so
/// the audio thread must never destroy one: it passes those it's done with back (see the audio
/// service's `AudioLinks::spentKeyboards`).
template <KeyModel K, Body B = AtTheBridge> struct Keyboard {
    KeyArray<K> keys;
    B body;
    /// The longest stretch handed to a key model at once. Longer blocks are split.
    std::size_t maxBlock = 1;
    /// What the keyboard has recovered from so far.
    Diagnostics diagnostics;
    /// Which keys are down: pressed and not yet released. A key's damper falls only when it's up
    /// and the sustain pedal is up too.
    std::array<bool, keyCount> keysDown{};
    /// Whether the sustain pedal is down, lifting every damper.
    bool sustain = false;
    /// Room for every key's force on the body over a stretch, a row of `maxBlock` samples a key,
    /// while it's handed on.
    std::vector<float> force;
    /// Room for the body's motion at every key over a stretch, the same, where the body carries
    /// it (`Carries`).
    std::vector<float> moved;
    /// Room for every key's force aside over a stretch (see `KeySound`), the same.
    std::vector<float> aside;
};

/// Builds a keyboard on `body` for a validated render configuration, calling `makeKey(note)` once
/// per key (A0 to C8). The factory is where each model gets prepared for the sample rate. Setup
/// code: may allocate; can't fail, because the configuration is already valid.
template <KeyModel K, Body B, std::invocable<int> F>
    requires std::same_as<std::invoke_result_t<F&, int>, K>
[[nodiscard]] Keyboard<K, B> makeKeyboard(const Valid<RenderConfig>& render, B body, F makeKey) {
    Keyboard<K, B> keyboard{.keys = {},
                            .body = std::move(body),
                            .maxBlock = render->maxBlock,
                            .diagnostics = {},
                            .keysDown = {},
                            .sustain = false,
                            .force = std::vector<float>(keyCount * render->maxBlock, 0.0F),
                            .moved = {},
                            .aside = {}};
    if constexpr (Carries<B>) {
        keyboard.moved.assign(keyCount * render->maxBlock, 0.0F);
        keyboard.aside.assign(keyCount * render->maxBlock, 0.0F);
    }
    for (std::size_t index = 0; index < keyCount; ++index) {
        keyboard.keys[index] = makeKey(lowestNote + static_cast<int>(index));
    }
    return keyboard;
}

/// The same, heard at the bridge (see `AtTheBridge`).
template <KeyModel K, std::invocable<int> F>
    requires std::same_as<std::invoke_result_t<F&, int>, K>
[[nodiscard]] Keyboard<K> makeKeyboard(const Valid<RenderConfig>& render, F makeKey) {
    return makeKeyboard<K>(render, AtTheBridge{}, std::move(makeKey));
}

/// Replaces NaN and infinite samples with silence, recording each one. Returns how many it fixed.
std::size_t replaceNonFinite(std::span<float> out, Diagnostics& diagnostics) noexcept;

/// Applies one event immediately: strikes a key, or lets its damper fall when it's released,
/// unless the sustain pedal is down; or moves the pedal. Going down, it lifts the damper off every
/// string, so one still ringing after its key came up rings on; coming up, it lets the dampers
/// fall on every key that isn't down. Notes off the keyboard are ignored and velocities outside 0-1
/// are clamped; both are recorded.
template <KeyModel K, Body B>
void apply(Keyboard<K, B>& keyboard, const NoteEvent& event) noexcept {
    if (const auto* on = std::get_if<NoteOn>(&event)) {
        const auto index = keyIndex(on->note);
        if (!index) {
            record(keyboard.diagnostics, "note outside A0-C8; ignored");
            return;
        }
        float velocity = on->velocity;
        if (std::isnan(velocity) || velocity < 0.0F || velocity > 1.0F) {
            record(keyboard.diagnostics, "velocity outside 0-1 (or NaN); clamped");
            velocity = velocity > 1.0F ? 1.0F : 0.0F;
        }
        keyboard.keysDown[*index] = true;
        keyboard.keys[*index] = strike(keyboard.keys[*index], velocity);
    } else if (const auto* off = std::get_if<NoteOff>(&event)) {
        const auto index = keyIndex(off->note);
        if (!index) {
            record(keyboard.diagnostics, "note outside A0-C8; ignored");
            return;
        }
        keyboard.keysDown[*index] = false;
        if (!keyboard.sustain) {
            keyboard.keys[*index] = release(keyboard.keys[*index]);
        }
    } else if (const auto* pedal = std::get_if<SustainPedal>(&event)) {
        if (pedal->down == keyboard.sustain) {
            return;
        }
        keyboard.sustain = pedal->down;
        for (std::size_t index = 0; index < keyCount; ++index) {
            if (!keyboard.keysDown[index]) {
                keyboard.keys[index] =
                    pedal->down ? lift(keyboard.keys[index]) : release(keyboard.keys[index]);
            }
        }
    }
}

/// A key model that can take new settings while it plays: `adopt(live, fresh)` returns `live`
/// with the settings of `fresh` (the same key built from new settings), keeping its sound.
template <typename K>
concept AdoptsSettings = KeyModel<K> && requires(const K& live, const K& fresh) {
    { adopt(live, fresh) } noexcept -> std::same_as<K>;
};

/// Gives every key of `live` the settings of the matching key in `fresh`, a keyboard built from
/// new settings at the same sample rate, and takes its body's settings and its `maxBlock`.
/// Sounding keys and a ringing body carry on (see the models' `adopt`), and the diagnostics are
/// kept. Real-time safe: never allocates, locks or throws, so the audio thread can call it between
/// blocks.
template <AdoptsSettings K, Body B>
void adoptSettings(Keyboard<K, B>& live, const Keyboard<K, B>& fresh) noexcept {
    for (std::size_t index = 0; index < keyCount; ++index) {
        live.keys[index] = adopt(live.keys[index], fresh.keys[index]);
    }
    adopt(live.body, fresh.body);
    live.maxBlock = fresh.maxBlock;
}

/// True when every key and the body are silent, so rendering more would only add zeros.
template <KeyModel K, Body B>
[[nodiscard]] bool allSilent(const Keyboard<K, B>& keyboard) noexcept {
    return isSilent(keyboard.body) &&
           std::ranges::all_of(keyboard.keys, [](const K& key) { return isSilent(key); });
}

/// Renders every sounding key and the body into `out`, which must start silent, handing models at
/// most `maxBlock` (and `keyStretch`) samples at a time: each key renders its force on the body
/// and what it sends the listener directly; then, `bodyBlock` samples at a time, the body takes
/// every key's force and rings, and makes that what's heard. (The keys render a whole stretch at
/// once because handing one a stretch costs a copy of it: a string key's state is large.) Where
/// the body moves the keys (`Carries`) and they listen (`Listens`), each key whose strings are
/// free is handed the body's motion at it, and is rendered while it's sounding or stirred.
template <KeyModel K, Body B> void renderSpan(Keyboard<K, B>& keyboard, Stereo out) noexcept {
    // Keyboard is a plain struct, so guard against a hand-built one with maxBlock 0 or no room.
    std::array<float, keyCount> spare{};
    const std::size_t room = keyboard.force.size() / keyCount;
    const std::span<float> rows =
        room > 0 ? std::span<float>(keyboard.force) : std::span<float>(spare);
    const std::size_t stride = std::max<std::size_t>(room, 1);
    const std::size_t step = std::clamp<std::size_t>(std::min(keyboard.maxBlock, keyStretch), 1, stride);
    constexpr bool moving = Carries<B> && Listens<K>;
    const bool roomToMove = keyboard.moved.size() >= keyCount * stride &&
                            keyboard.aside.size() >= keyCount * stride;
    std::array<bool, keyCount> sounding{};
    std::array<bool, keyCount> loose{};
    for (std::size_t start = 0; start < out.size(); start += step) {
        const std::size_t length = std::min(step, out.size() - start);
        const Stereo chunk = out.subspan(start, length);
        if constexpr (moving) {
            for (std::size_t index = 0; index < keyCount; ++index) {
                loose[index] = roomToMove && undamped(keyboard.keys[index]);
            }
            listen(keyboard.body, std::span<const bool>(loose));
        }
        for (std::size_t index = 0; index < keyCount; ++index) {
            K& key = keyboard.keys[index];
            sounding[index] = !isSilent(key);
            std::span<const float> bridge{};
            if constexpr (moving) {
                if (loose[index]) {
                    const std::span<float> moved =
                        std::span(keyboard.moved).subspan(index * stride, length);
                    if (motion(keyboard.body, index, moved)) {
                        bridge = moved;
                        sounding[index] = sounding[index] || stirred(key, bridge);
                    }
                }
            }
            if (sounding[index]) {
                const std::span<float> force = rows.subspan(index * stride, length);
                std::ranges::fill(force, 0.0F);
                std::span<float> aside{};
                if constexpr (moving) {
                    if (roomToMove) {
                        aside = std::span(keyboard.aside).subspan(index * stride, length);
                        std::ranges::fill(aside, 0.0F);
                    }
                }
                key = renderAdd(
                    key, KeySound{.body = force, .heard = chunk, .bridge = bridge, .aside = aside});
            }
        }
        for (std::size_t piece = 0; piece < length; piece += bodyBlock) {
            const std::size_t count = std::min(bodyBlock, length - piece);
            const Stereo part = chunk.subspan(piece, count);
            for (std::size_t index = 0; index < keyCount; ++index) {
                if (sounding[index]) {
                    const std::span<const float> force(rows.subspan((index * stride) + piece, count));
                    if constexpr (moving) {
                        if (roomToMove) {
                            excite(keyboard.body, index, force,
                                   std::span<const float>(std::span(keyboard.aside)
                                                              .subspan((index * stride) + piece, count)),
                                   part);
                            continue;
                        }
                    }
                    excite(keyboard.body, index, force, part);
                }
            }
            ring(keyboard.body, part);
        }
    }
}

/// Renders one block into `out` (overwriting it), applying each event at its exact sample
/// offset within the block. `events` should be sorted by `at`, each no later than `out.size()`.
///
/// Real-time safe: never allocates, never throws, never stops. Problems (an oversized block,
/// unsorted or late events, non-finite samples) are fixed up and recorded in the keyboard's
/// diagnostics.
template <KeyModel K, Body B>
void render(Keyboard<K, B>& keyboard, Stereo out, std::span<const TimedEvent> events) noexcept {
    std::ranges::fill(out.left, 0.0F);
    std::ranges::fill(out.right, 0.0F);
    if (out.size() > keyboard.maxBlock) {
        record(keyboard.diagnostics, "block longer than maxBlock; rendered in chunks");
    }

    // Render the stretch up to each event, then apply the event.
    std::size_t position = 0;
    for (const auto& timed : events) {
        std::size_t at = timed.at;
        if (at < position) {
            record(keyboard.diagnostics, "event before the previous one; moved forward");
            at = position;
        }
        if (at > out.size()) {
            record(keyboard.diagnostics, "event past the end of the block; applied at the end");
            at = out.size();
        }
        renderSpan(keyboard, out.subspan(position, at - position));
        apply(keyboard, timed.event);
        position = at;
    }
    renderSpan(keyboard, out.subspan(position));

    replaceNonFinite(out.left, keyboard.diagnostics);
    replaceNonFinite(out.right, keyboard.diagnostics);
}

} // namespace pianolab::engine_core
