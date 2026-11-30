#pragma once

#include <cstddef>
#include <variant>

namespace pianolab::engine_core {

/// A key is pressed. `note` is a MIDI note number (A0 = 21 ... C8 = 108); `velocity` is
/// normalised to 0.0-1.0.
struct NoteOn {
    int note = 0;
    float velocity = 0.0F;
};

/// A key is released.
struct NoteOff {
    int note = 0;
};

/// The sustain pedal goes down (`down`) or comes up. While it's down every damper is lifted, so a
/// released key's string rings on as if held; when it comes up, the dampers fall on every key not
/// held down.
struct SustainPedal {
    bool down = false;
};

/// Something a player does to the keyboard: a key or the sustain pedal.
using NoteEvent = std::variant<NoteOn, NoteOff, SustainPedal>;

/// A note event stamped with the sample it happens at.
///
/// What `at` counts from depends on where the event is used: within `render` it is the offset
/// into the current block; within `renderOffline` it is the absolute sample from the start.
struct TimedEvent {
    std::size_t at = 0;
    NoteEvent event;
};

/// A key press of MIDI `note` with `velocity` (0-1), happening at sample `at`.
[[nodiscard]] constexpr TimedEvent noteOn(std::size_t at, int note, float velocity) noexcept {
    return {.at = at, .event = NoteOn{.note = note, .velocity = velocity}};
}

/// A key release of MIDI `note`, happening at sample `at`.
[[nodiscard]] constexpr TimedEvent noteOff(std::size_t at, int note) noexcept {
    return {.at = at, .event = NoteOff{.note = note}};
}

/// The sustain pedal going down (`down`) or coming up, happening at sample `at`.
[[nodiscard]] constexpr TimedEvent sustainPedal(std::size_t at, bool down) noexcept {
    return {.at = at, .event = SustainPedal{.down = down}};
}

} // namespace pianolab::engine_core
