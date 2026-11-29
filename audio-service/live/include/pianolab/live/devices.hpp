#pragma once

#include <pianolab/engine_core/error.hpp>
#include <pianolab/settings/settings.hpp>

#include <cstddef>
#include <string>
#include <vector>

/// Choosing the audio and MIDI devices from the user's settings and what's plugged in. Plain
/// data in, plain data out, with no JUCE, so the rules are tested without devices.
namespace pianolab::live {

/// One kind of audio device the system offers (e.g. "Windows Audio", "ASIO") and its outputs.
struct AudioDeviceType {
    std::string name;
    std::vector<std::string> outputs; ///< the output devices' names
    std::size_t defaultOutput = 0;    ///< the index in `outputs` of the type's default output
};

/// The audio output to open.
struct AudioChoice {
    std::string type;   ///< the device type's name; empty when there's no output at all
    std::string output; ///< the output device's name; empty when there's no output at all
    std::vector<engine_core::Error> warnings; ///< each setting that couldn't be followed
};

/// Chooses the audio output for `settings` from `available` (in the system's order).
///
/// An empty `type` picks the first type with an output, and an empty `output` that type's default
/// output. An `output` named without a `type` picks the first type that has it. A named type or
/// output that isn't there (names must match exactly) is reported in
/// `warnings`, listing what is there, and the default is used instead; so is a named type with no
/// outputs. With no outputs anywhere, both names come back empty.
[[nodiscard]] AudioChoice chooseAudioOutput(const settings::AudioSettings& settings,
                                            const std::vector<AudioDeviceType>& available);

/// The MIDI inputs to open.
struct MidiChoice {
    std::vector<std::size_t> inputs;          ///< indices into the available inputs, in order
    std::vector<engine_core::Error> warnings; ///< each named input that isn't there
};

/// Chooses the MIDI inputs for `settings` from the names of the `available` inputs.
///
/// No inputs named opens every input. Otherwise every available input with a listed name opens
/// (names must match exactly; two inputs with the same name both open). A listed name that isn't
/// there is reported in `warnings`, once; if none of them is there, every input opens, so a
/// keyboard plugged into another port still plays.
[[nodiscard]] MidiChoice chooseMidiInputs(const settings::MidiSettings& settings,
                                          const std::vector<std::string>& available);

/// A MIDI input the system has.
struct MidiInputInfo {
    std::string id;   ///< the system's identifier for it, unique even when names are the same
    std::string name; ///< as the system names it
    /// Equal when the identifier and the name are.
    friend bool operator==(const MidiInputInfo&, const MidiInputInfo&) = default;
};

/// A MIDI input that is open, and the input queue (slot) its notes go to.
struct OpenMidiInput {
    MidiInputInfo device;
    std::size_t slot = 0;
    /// Equal when the device and the slot are.
    friend bool operator==(const OpenMidiInput&, const OpenMidiInput&) = default;
};

/// How to go from the MIDI inputs open now to the ones that should be.
struct MidiPlan {
    std::vector<OpenMidiInput> close; ///< open inputs to stop: gone, or no longer chosen
    std::vector<OpenMidiInput> open;  ///< inputs to open, each with a free slot
    /// Chosen inputs left closed because every slot is taken.
    std::vector<MidiInputInfo> noSlot;
    std::vector<engine_core::Error> warnings; ///< from `chooseMidiInputs`
};

/// Plans the MIDI inputs for `settings` (chosen as `chooseMidiInputs` does, by name) out of the
/// `available` inputs, given those already `open`, with `slotCount` slots numbered from 0.
///
/// Inputs are told apart by `id`. An open input that is still chosen stays open in its slot, so
/// plugging in or unplugging one keyboard never disturbs another. The rest of the open inputs
/// close, and their slots are free for the inputs that open, which take the lowest free slots in
/// the order of `available`. Closing comes first: a slot may be closed and reopened in one plan.
[[nodiscard]] MidiPlan planMidiInputs(const settings::MidiSettings& settings,
                                      const std::vector<MidiInputInfo>& available,
                                      const std::vector<OpenMidiInput>& open,
                                      std::size_t slotCount);

} // namespace pianolab::live
