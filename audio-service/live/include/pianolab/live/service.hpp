#pragma once

#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/live/audio_core.hpp>
#include <pianolab/live/recorder.hpp>
#include <pianolab/logging/log.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// The audio service's main-thread logic: answering commands from the service pipe, keeping the
/// settings it was given, and turning what the audio side publishes into events. Free of JUCE:
/// the devices are behind `ServiceHooks`, so tests drive it with stand-ins.
namespace pianolab::live {

/// What the service needs from the devices side. Each is called on the main thread.
struct ServiceHooks {
    /// Plays a note from the screen.
    std::function<void(const engine_core::NoteEvent&)> playNote;
    /// Gives the playing piano new settings; notes ringing carry on with them.
    std::function<void(const models::PianoConfig&)> changePiano;
    /// Opens the audio and MIDI devices for `settings`, or reopens them, finishing any recording.
    std::function<void(const settings::Settings&)> restartDevices;
    /// The audio outputs and MIDI inputs there are.
    std::function<pipe::Devices()> listDevices;
    /// What's open and running.
    std::function<pipe::Status()> status;
    /// Starts recording the output; returns the new file, or why it can't.
    std::function<std::expected<std::filesystem::path, engine_core::Error>()> startRecording;
    /// Stops recording; returns the finished file, or why it can't.
    std::function<std::expected<RecordingSummary, engine_core::Error>()> stopRecording;
    /// Solves the soundboard's modes for `settings` now, before the piano first plays (step 6.4:
    /// its strings end on it), and says what was found.
    std::function<pipe::SoundboardModes(const settings::Settings&)> solveBoardNow;
    /// Solves the soundboard's modes for `settings` (step 6.3), off the main thread; the result
    /// is sent as a `soundboardModes` event when it's ready, and the piano playing moves onto it.
    std::function<void(const settings::Settings&)> solveBoard;
};

/// The main thread's state between commands.
struct ServiceState {
    settings::Settings settings; ///< the settings in use
    /// Whether `settings.init` has started the devices; until then, other commands are refused.
    bool started = false;
};

/// The audio service's sections and settings, for the web server's settings layer (printed by
/// `piano-lab-audio schema`).
[[nodiscard]] pipe::SettingsSchema settingsSchema();

/// Answers one line from the service pipe. Returns the lines to write to stdout, in order: the
/// reply (for requests with an id) and any events, e.g. `settings` after a change. A bad line
/// gets a JSON-RPC error reply when it has an id or isn't a request at all; a bad notification
/// (which has no one to reply to) is logged instead.
///
/// `settings.init` comes first: it sets the settings over the built-in ones and opens the
/// devices. A value it can't use keeps its built-in value, with a warning in the log, so the piano
/// always starts; the reply says what it started with. Until then every other command is refused,
/// and afterwards `settings.init` is.
/// `settings.set` applies valid changes at once: device settings reopen the devices, and the rest
/// go to the playing piano. Invalid settings are rejected whole, with the reasons in the error's
/// message. Saving them is the web server's job.
[[nodiscard]] std::vector<std::string> handleLine(ServiceState& state, const ServiceHooks& hooks,
                                                  const logging::Log& log, std::string_view line);

/// What the last events said, so the next ones only report changes.
struct EventState {
    HeldKeys keys{};        ///< the keys held down, as last reported
    bool sustain = false;   ///< whether the sustain pedal is down, as last reported
    bool levelSent = false; ///< whether the last `level` event was above silence
    /// When the load was last taken, in seconds on the clock `liveEvents` is given; none yet.
    std::optional<double> loadTakenAt;
    pipe::Load load; ///< the load as last reported, for `status`
};

/// How often the load is reported, in seconds.
inline constexpr double loadInterval = 1.0;

/// The events for what the audio side published since the last call, `now` being the time in
/// seconds on any steady clock: `keys` when the keys held down changed, `played` with the notes
/// played since, `pedal` when the sustain
/// pedal did, `level` while anything
/// sounds (plus one at 0 when it falls silent), and `load` every `loadInterval`. The first call
/// starts the load's first interval.
[[nodiscard]] std::vector<pipe::Event> liveEvents(EventState& state, AudioLinks& links, double now);

/// The MIDI note numbers of the keys in `keys`, lowest first.
[[nodiscard]] std::vector<int> heldNotes(const HeldKeys& keys);

/// A new recording's file in `folder`: "piano-lab <stamp>.wav", where `stamp` is the local time
/// (e.g. "2026-11-27 15-04-32"), with " (2)", " (3)", ... added if that file already exists.
[[nodiscard]] std::filesystem::path recordingPath(const std::filesystem::path& folder,
                                                  std::string_view stamp);

} // namespace pianolab::live
