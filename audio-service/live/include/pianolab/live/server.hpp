#pragma once

#include <pianolab/live/pipe_io.hpp>
#include <pianolab/settings/settings.hpp>

#include <atomic>
#include <filesystem>
#include <optional>
#include <string>

namespace pianolab::live {

/// What the audio service starts with.
struct ServiceOptions {
    std::filesystem::path recordingsFolder; ///< where recordings go; created when needed
    std::string version;                    ///< the program's version, for the `ready` event
};

/// Runs the audio service in the foreground, on the calling thread (which becomes JUCE's message
/// thread), until stdin ends or `stopRequested` becomes true.
///
/// Plays the piano through the audio output and from the MIDI inputs the settings name. By
/// default that's the first device type's default output (Windows Audio, shared, on Windows) at
/// 48 kHz if the device allows, with the device's own buffer size, and every MIDI input. Device
/// problems never stop it: a device that isn't there is replaced by the default, with no audio
/// device it keeps running silently, and inputs that fail to open are skipped. They're lasting
/// problems (see `problems.hpp`): each is logged to `logs.problems` as it begins, and the list
/// of those true now is sent in a `problems` event whenever it changes. MIDI inputs plugged in or
/// out while it runs are opened or closed by the same rules, without interrupting audio, and
/// announced with a `devices` event.
///
/// Reads service pipe commands from stdin and writes replies and events to stdout (see
/// `pianolab::pipe`): a `ready` event once it's listening, then, once `settings.init` has given it
/// its settings and opened the devices, `keys` and `level` events as the piano plays, and
/// `settings` after a change. (Log messages become `log` events when `logs` sends them there: see
/// `withLogEvents`.) Setting changes apply live: device settings reopen the devices (finishing any
/// recording), and the rest reach notes already ringing. It never reads or writes the settings
/// file: the web server's settings layer does.
void runService(const ServiceOptions& options, const ServiceLogs& logs,
                const std::atomic<bool>& stopRequested);

} // namespace pianolab::live
