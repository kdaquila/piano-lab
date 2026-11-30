#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/diagnostics.hpp>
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

namespace pianolab::engine_core {

/// Number of keys on a standard piano.
inline constexpr std::size_t keyCount = 88;
/// MIDI note number of the lowest key (A0).
inline constexpr int lowestNote = 21;
/// MIDI note number of the highest key (C8).
inline constexpr int highestNote = lowestNote + static_cast<int>(keyCount) - 1;

/// The key index for a MIDI note (0 = A0, 87 = C8), or nothing if the note is off the keyboard.
[[nodiscard]] constexpr std::optional<std::size_t> keyIndex(int note) noexcept {
    if (note < lowestNote || note > highestNote) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(note - lowestNote);
}

/// What a key model must provide: a copyable value plus five functions, found by argument-
/// dependent lookup in the model's namespace. Each takes the current key and returns the new one
/// (state in, state out); `renderAdd` also adds the key's sound into `out`. `release` lets the
/// damper fall on the string and `lift` takes it off again without striking (the sustain pedal
/// going down); both are applied whether or not they change anything.
///
/// Real-time rules: none of these may allocate, lock, block or do I/O, and all are noexcept.
template <typename K>
concept KeyModel =
    std::copyable<K> && requires(const K& key, float velocity, std::span<float> out) {
        { strike(key, velocity) } noexcept -> std::same_as<K>;
        { release(key) } noexcept -> std::same_as<K>;
        { lift(key) } noexcept -> std::same_as<K>;
        { renderAdd(key, out) } noexcept -> std::same_as<K>;
        { isSilent(key) } noexcept -> std::same_as<bool>;
    };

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

/// All 88 keys, each holding its model for the life of the engine, plus what went wrong so far.
///
/// There is no voice pool and no voice stealing: re-striking a key excites the same model again,
/// as on a real piano. Make one with `makeKeyboard`. Its keys are on the heap (see `KeyArray`), so
/// the audio thread must never destroy one: it passes those it's done with back (see the audio
/// service's `AudioLinks::spentKeyboards`).
template <KeyModel K> struct Keyboard {
    KeyArray<K> keys;
    /// The longest stretch handed to a key model at once. Longer blocks are split.
    std::size_t maxBlock = 1;
    /// What the keyboard has recovered from so far.
    Diagnostics diagnostics;
    /// Which keys are down: pressed and not yet released. A key's damper falls only when it's up
    /// and the sustain pedal is up too.
    std::array<bool, keyCount> keysDown{};
    /// Whether the sustain pedal is down, lifting every damper.
    bool sustain = false;
};

/// Builds a keyboard for a validated render configuration, calling `makeKey(note)` once per key
/// (A0 to C8). The factory is where each model gets prepared for the sample rate. Setup code:
/// may allocate; can't fail, because the configuration is already valid.
template <KeyModel K, std::invocable<int> F>
    requires std::same_as<std::invoke_result_t<F&, int>, K>
[[nodiscard]] Keyboard<K> makeKeyboard(const Valid<RenderConfig>& render, F makeKey) {
    Keyboard<K> keyboard{.keys = {},
                         .maxBlock = render->maxBlock,
                         .diagnostics = {},
                         .keysDown = {},
                         .sustain = false};
    for (std::size_t index = 0; index < keyCount; ++index) {
        keyboard.keys[index] = makeKey(lowestNote + static_cast<int>(index));
    }
    return keyboard;
}

/// Replaces NaN and infinite samples with silence, recording each one. Returns how many it fixed.
std::size_t replaceNonFinite(std::span<float> out, Diagnostics& diagnostics) noexcept;

/// Applies one event immediately: strikes a key, or lets its damper fall when it's released,
/// unless the sustain pedal is down; or moves the pedal. Going down, it lifts the damper off every
/// string, so one still ringing after its key came up rings on; coming up, it lets the dampers
/// fall on every key that isn't down. Notes off the keyboard are ignored and velocities outside 0-1
/// are clamped; both are recorded.
template <KeyModel K> void apply(Keyboard<K>& keyboard, const NoteEvent& event) noexcept {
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
/// new settings at the same sample rate, and takes its `maxBlock`. Sounding keys carry on (see
/// the model's `adopt`), and the diagnostics are kept. Real-time safe: never allocates, locks or
/// throws, so the audio thread can call it between blocks.
template <AdoptsSettings K>
void adoptSettings(Keyboard<K>& live, const Keyboard<K>& fresh) noexcept {
    for (std::size_t index = 0; index < keyCount; ++index) {
        live.keys[index] = adopt(live.keys[index], fresh.keys[index]);
    }
    live.maxBlock = fresh.maxBlock;
}

/// True when every key is silent, so rendering more would only add zeros.
template <KeyModel K> [[nodiscard]] bool allSilent(const Keyboard<K>& keyboard) noexcept {
    return std::ranges::all_of(keyboard.keys, [](const K& key) { return isSilent(key); });
}

/// Adds every sounding key into `out`, handing models at most `maxBlock` samples at a time.
template <KeyModel K> void renderSpan(Keyboard<K>& keyboard, std::span<float> out) noexcept {
    // Keyboard is a plain struct, so guard against a hand-built one with maxBlock 0.
    const std::size_t step = std::max<std::size_t>(keyboard.maxBlock, 1);
    for (std::size_t start = 0; start < out.size(); start += step) {
        const auto chunk = out.subspan(start, std::min(step, out.size() - start));
        for (auto& key : keyboard.keys) {
            if (!isSilent(key)) {
                key = renderAdd(key, chunk);
            }
        }
    }
}

/// Renders one block into `out` (overwriting it), applying each event at its exact sample
/// offset within the block. `events` should be sorted by `at`, each no later than `out.size()`.
///
/// Real-time safe: never allocates, never throws, never stops. Problems (an oversized block,
/// unsorted or late events, non-finite samples) are fixed up and recorded in the keyboard's
/// diagnostics.
template <KeyModel K>
void render(Keyboard<K>& keyboard, std::span<float> out,
            std::span<const TimedEvent> events) noexcept {
    std::ranges::fill(out, 0.0F);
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

    replaceNonFinite(out, keyboard.diagnostics);
}

} // namespace pianolab::engine_core
