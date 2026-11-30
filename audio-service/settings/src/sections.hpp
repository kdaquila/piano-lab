#pragma once

// The settings file's sections, listed once for the library's own files.

#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/settings/settings.hpp>

#include <string_view>
#include <tuple>

namespace pianolab::settings::detail {

/// One section of the settings file.
struct Section {
    std::string_view name;  ///< e.g. "string"; settings are named "string.gain"
    std::string_view about; ///< one line on what it's for, for the file
    bool devices = false;   ///< it sets up the audio or MIDI devices, not the piano
    /// A name the file can't set in this section although people may expect it to; empty when
    /// there's none. See `SectionInfo`.
    std::string_view notSettable;
    std::string_view notSettableReason; ///< why `notSettable` can't be set here
};

/// Calls `visit(section, part, fields)` for each section of `settings` (a `Settings`, const or
/// not), in the order the file lists them: `part` is the struct the section sets and `fields` its
/// field table.
template <typename S, typename F> void forEachSection(S& settings, const F& visit) {
    visit(Section{.name = "audio",
                  .about = "The audio output piano-lab plays through",
                  .devices = true,
                  .notSettable = {},
                  .notSettableReason = {}},
          settings.audio, std::tuple_cat(audioTextFields, audioNumberFields));
    visit(Section{.name = "midi",
                  .about = "The MIDI inputs piano-lab listens to",
                  .devices = true,
                  .notSettable = {},
                  .notSettableReason = {}},
          settings.midi, midiFields);
    visit(Section{.name = "tuning",
                  .about = "How the piano is tuned",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {}},
          settings.piano.tuning, engine_core::tuningConfigFields);
    visit(Section{.name = "string",
                  .about = "The strings: how each key's string rings, decays and is damped",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {}},
          settings.piano.string, models::stringConfigFields);
    visit(Section{.name = "hammer",
                  .about =
                      "The hammers: where each strikes its string, and how long its felt stays on",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {}},
          settings.piano.hammer, models::hammerConfigFields);
    visit(Section{.name = "render",
                  .about = "How the engine renders (the sample rate comes from the audio device)",
                  .devices = false,
                  .notSettable = "sampleRate",
                  .notSettableReason = "the audio device decides it (ask for one with "
                                       "audio.sampleRate), and 'piano-lab render --sample-rate' "
                                       "offline"},
          settings.piano.render, renderFileFields);
}

} // namespace pianolab::settings::detail
