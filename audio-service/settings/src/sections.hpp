#pragma once

// The settings file's sections, listed once for the library's own files.

#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/settings/settings.hpp>

#include <array>
#include <span>
#include <string_view>
#include <tuple>

namespace pianolab::settings::detail {

/// A name a section held once but no longer uses, and why.
struct Retired {
    std::string_view name;
    std::string_view reason;
};

/// One section of the settings file.
struct Section {
    std::string_view name;  ///< e.g. "string"; settings are named "string.gain"
    std::string_view about; ///< one line on what it's for, for the file
    bool devices = false;   ///< it sets up the audio or MIDI devices, not the piano
    /// A name the file can't set in this section although people may expect it to; empty when
    /// there's none. See `SectionInfo`.
    std::string_view notSettable;
    std::string_view notSettableReason; ///< why `notSettable` can't be set here
    /// Names this section held once but no longer uses; empty when there are none. See
    /// `SectionInfo`.
    std::span<const Retired> retired;
};

/// Why the strings' stiffness settings went (step 4.3).
inline constexpr std::string_view stiffnessFromDesign =
    "the strings' stiffness now comes from their design (length, coreDiameter, woundStrings, "
    "windingDiameter, youngsModulus)";
/// Why the felt's linear stiffness went (step 4.4).
inline constexpr std::string_view feltIsNonlinear =
    "the felt now pushes back as K x^p (feltStiffness and feltExponent)";

/// Why the decay settings went (step 5.1).
inline constexpr std::string_view decayFromLosses =
    "each partial's decay now comes from what it loses to the bridge, inside the string and to "
    "the air, from the strings' design";

/// The `[string]` settings replaced by the strings' design (step 4.3), the strike (step 4.4) and
/// the strings' losses (step 5.1).
inline constexpr std::array retiredStringSettings{
    Retired{.name = "bassInharmonicityA0", .reason = stiffnessFromDesign},
    Retired{.name = "bassInharmonicityFall", .reason = stiffnessFromDesign},
    Retired{.name = "attackT60", .reason = "the hammer's strike now shapes each note's attack"},
    Retired{.name = "decayT60", .reason = decayFromLosses},
    Retired{.name = "decayT60Low", .reason = decayFromLosses},
    Retired{.name = "decayT60High", .reason = decayFromLosses},
    Retired{.name = "partialLossT60", .reason = decayFromLosses},
};

/// The `[hammer]` settings the felt's nonlinear law replaced (step 4.4).
inline constexpr std::array retiredHammerSettings{
    Retired{.name = "stiffness", .reason = feltIsNonlinear},
    Retired{.name = "stiffnessLow", .reason = feltIsNonlinear},
    Retired{.name = "stiffnessHigh", .reason = feltIsNonlinear},
};

/// Calls `visit(section, part, fields)` for each section of `settings` (a `Settings`, const or
/// not), in the order the file lists them: `part` is the struct the section sets and `fields` its
/// field table.
template <typename S, typename F> void forEachSection(S& settings, const F& visit) {
    visit(Section{.name = "audio",
                  .about = "The audio output piano-lab plays through",
                  .devices = true,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = {}},
          settings.audio, std::tuple_cat(audioTextFields, audioNumberFields));
    visit(Section{.name = "midi",
                  .about = "The MIDI inputs piano-lab listens to",
                  .devices = true,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = {}},
          settings.midi, midiFields);
    visit(Section{.name = "tuning",
                  .about = "How the piano is tuned",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = {}},
          settings.piano.tuning, engine_core::tuningConfigFields);
    visit(Section{.name = "string",
                  .about = "The strings: how each is made, and how it rings, decays and is damped",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = retiredStringSettings},
          settings.piano.string, models::stringConfigFields);
    visit(Section{.name = "hammer",
                  .about = "The hammers: where each strikes its string, how heavy it is, and its "
                           "felt",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = retiredHammerSettings},
          settings.piano.hammer, models::hammerConfigFields);
    visit(Section{.name = "soundboard",
                  .about =
                      "The soundboard: its outline and ribs, and how the strings lie across it "
                      "to its bridges",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = {}},
          settings.piano.soundboard, models::soundboardConfigFields);
    visit(Section{.name = "touch",
                  .about = "The touch: how hard a key must be played for soft and loud, to suit "
                           "the keyboard played. The keyboard's, not the piano's sound",
                  .devices = false,
                  .notSettable = {},
                  .notSettableReason = {},
                  .retired = {}},
          settings.piano.touch, models::touchConfigFields);
    visit(Section{.name = "render",
                  .about = "How the engine renders (the sample rate comes from the audio device)",
                  .devices = false,
                  .notSettable = "sampleRate",
                  .notSettableReason = "the audio device decides it (ask for one with "
                                       "audio.sampleRate), and 'piano-lab render --sample-rate' "
                                       "offline",
                  .retired = {}},
          settings.piano.render, renderFileFields);
}

} // namespace pianolab::settings::detail
