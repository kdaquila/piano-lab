#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/// The service pipe: the private link between the web server and the audio service. Messages are
/// JSON-RPC 2.0 (https://www.jsonrpc.org/specification), one per line (JSON Lines), on the audio
/// service's stdin (commands) and stdout (replies and events).
///
/// This library only reads and writes the messages; it knows nothing about devices or the engine.
/// The JSON library behind it (Glaze) is used by one `.cpp` file only.
namespace pianolab::pipe {

/// The longest line the audio service reads, in bytes. Longer lines are rejected whole, so a line
/// that never ends (a bug) can't use up memory. It's far above anything the web server sends (the
/// largest, every setting at its longest, is about 100 KB), so it needn't grow as settings are
/// added; `ready` reports it, and the web server checks each line against it before sending.
inline constexpr std::size_t maxLineBytes = std::size_t{1024} * 1024;

/// JSON-RPC 2.0's standard error codes, used in error replies.
namespace error_code {
/// The line isn't JSON.
inline constexpr int parseError = -32'700;
/// The line is JSON, but not a JSON-RPC 2.0 request.
inline constexpr int invalidRequest = -32'600;
/// No such method.
inline constexpr int methodNotFound = -32'601;
/// The method exists, but its parameters are wrong (missing, extra, or the wrong type).
inline constexpr int invalidParams = -32'602;
/// The request was read, but couldn't be carried out (e.g. a setting out of range, or nothing
/// to stop). The message says why.
inline constexpr int failed = -32'000;
} // namespace error_code

/// One setting's value: a number, a text, or a list of texts (e.g. MIDI input names).
using SettingValue =
    std::variant<double, std::string, std::vector<std::string>, std::vector<std::vector<double>>>;

/// Settings by name, e.g. `{"string.gain": 0.5}`.
using SettingValues = std::map<std::string, SettingValue>;

/// `note.on`: a key pressed on screen.
struct NoteOn {
    int key = 0;           ///< MIDI note number; off-keyboard notes are ignored by the engine
    double velocity = 0.0; ///< 0 to 1; the engine clamps anything outside
};

/// `note.off`: a key released on screen.
struct NoteOff {
    int key = 0; ///< MIDI note number
};

/// `pedal`: the sustain pedal put down or lifted on screen.
struct SustainPedal {
    bool down = false;
};

/// `settings.init`: the settings to start with, sent once after `ready`. Only then are the devices
/// opened; until then, other commands are refused. Settings not named keep their built-in value;
/// the whole set is rejected if any value is unknown or out of range.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct InitSettings {
    SettingValues values;
};

/// `settings.set`: change some settings, applied live. The whole set is rejected if any value is
/// unknown or out of range. (The web server's settings layer saves them.)
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct SetSettings {
    SettingValues values;
};

/// `devices.list`: the audio outputs and MIDI inputs there are.
struct ListDevices {};

/// `recording.start`: start recording the output to a new WAV file.
struct StartRecording {};

/// `recording.stop`: stop recording and finish the file.
struct StopRecording {};

/// `status`: what's running (see `Status`).
struct GetStatus {};

/// A command the web server sends.
using Command = std::variant<NoteOn, NoteOff, SustainPedal, InitSettings, SetSettings, ListDevices,
                             StartRecording, StopRecording, GetStatus>;

/// A command read from the pipe. With an `id`, the web server waits for a reply carrying the same
/// `id`; without one (a JSON-RPC notification, e.g. `note.on`), no reply is sent.
struct Request {
    std::optional<std::int64_t> id;
    Command command;
};

/// A JSON-RPC error: what went wrong, for the reply.
struct RpcError {
    /// The request's id when it could be read, so the reply reaches whoever is waiting.
    std::optional<std::int64_t> id;
    int code = error_code::invalidRequest; ///< one of `error_code`
    std::string message;                   ///< what went wrong, for people
};

/// Reads one line from the pipe (without its line ending). Returns an `RpcError` for anything
/// that isn't a valid request: not JSON, not JSON-RPC 2.0, an unknown method, or wrong
/// parameters (missing, unknown or of the wrong type). Never throws or crashes, whatever the
/// line holds.
[[nodiscard]] std::expected<Request, RpcError> readRequest(std::string_view line);

/// How one setting is described in the settings schema (see `SettingsSchema`).
struct SettingInfo {
    std::string name;             ///< e.g. "string.gain"
    std::string kind;             ///< "number", "text", "textList" or "curve"
    std::optional<double> min;    ///< numbers only: the smallest valid value
    std::optional<double> max;    ///< numbers only: the largest valid value
    std::string unit;             ///< e.g. "s" or "Hz"; empty when it has none
    std::string description;      ///< one line for people
    SettingValue defaultValue;    ///< the built-in value
    bool integer = false;         ///< numbers only: whole numbers only
    bool restartsDevices = false; ///< changing it reopens the audio or MIDI devices
    bool startupOnly = false;     ///< read only when piano-lab starts, never changed while it runs
    /// Curves only: the two settings a curve replaces, a value at A0 and one at C8, by full name;
    /// left out when there are none.
    std::optional<std::vector<std::string>> replaces;
};

/// A setting a section no longer uses, and why.
struct RetiredSetting {
    std::string name;
    std::string reason;
};

/// One section of the settings file, as the web server's settings layer reads and writes it.
struct SectionInfo {
    std::string name;                    ///< e.g. "string"
    std::string about;                   ///< one line on what it's for, for the file
    bool devices = false;                ///< it sets up the audio or MIDI devices, not the piano
    std::string notSettable;             ///< a name the section can't set; empty when there's none
    std::string notSettableReason;       ///< why `notSettable` can't be set there
    std::vector<RetiredSetting> retired; ///< names the section no longer uses; may be empty
};

/// A preset: several settings set together, e.g. a whole piano's strings.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct PresetInfo {
    std::string name;     ///< e.g. "concertGrand"
    std::string title;    ///< for people, e.g. "Concert grand (Steinway D)"
    std::string about;    ///< where it comes from, cited
    SettingValues values; ///< the settings it sets
};

/// The audio service's part of the settings file: its sections and settings, in the file's order.
/// `piano-lab-audio schema` prints it, for the web server's settings layer.
struct SettingsSchema {
    std::vector<SectionInfo> sections;
    std::vector<SettingInfo> settings;
    std::vector<PresetInfo> presets;
};

/// `schema` as JSON text, on one line.
[[nodiscard]] std::string schemaText(const SettingsSchema& schema);

/// The settings `piano-lab render` gives `piano-lab-audio render --settings-stdin`, as JSON on its
/// stdin: the web server's settings layer reads the settings file, so the renderer never does.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct RenderSettings {
    /// Where they came from, for the summary, e.g. "D:/piano-lab/settings.toml"; empty for the
    /// built-in settings.
    std::string source;
    /// Settings by name; those not named keep their built-in value.
    SettingValues values;
    /// Problems found in the settings file, reported with the render's own.
    std::vector<std::string> warnings;
};

/// Reads `RenderSettings` from JSON `text`, or says why it can't.
[[nodiscard]] std::expected<RenderSettings, std::string> readRenderSettings(std::string_view text);

/// One kind of audio device and its outputs, for `devices.list`.
struct AudioDeviceList {
    std::string type;                 ///< e.g. "Windows Audio" or "ASIO"
    std::vector<std::string> outputs; ///< as the system names them
};

/// The reply to `devices.list`, and the `devices` event: sent when the MIDI inputs plugged in
/// change.
struct Devices {
    std::vector<AudioDeviceList> audio;
    std::vector<std::string> midi; ///< MIDI inputs, as the system names them
};

/// How much of the audio blocks' time rendering took, over the last second or so: 1 is all of
/// it, and more means blocks were late (heard as glitches). Also an event, once a second while a
/// device is open.
struct Load {
    double peak = 0.0;    ///< the busiest block's share
    double average = 0.0; ///< the share over all the blocks
};

/// The reply to `status`.
struct Status {
    std::string audioType;               ///< the open device's type; empty when none is open
    std::string audioOutput;             ///< the open output; empty when none is open
    double sampleRate = 0.0;             ///< in hertz; 0 when no device is open
    int bufferSize = 0;                  ///< in samples; 0 when no device is open
    std::vector<std::string> midiInputs; ///< the MIDI inputs that are open
    bool recording = false;
    /// Blocks the audio thread took longer to render than they last, since the device opened:
    /// each one almost certainly an audible glitch.
    std::uint64_t lateBlocks = 0;
    /// Glitches the audio driver itself counted, since the device opened; left out when the
    /// driver doesn't count them.
    std::optional<int> driverXruns;
    /// The load over the last second or so; 0 when no device is open.
    Load load;
};

/// The reply to `recording.start`.
struct RecordingStarted {
    std::string file; ///< where it's being written, UTF-8
};

/// The reply to `recording.stop`.
struct RecordingStopped {
    std::string file;     ///< the finished file, UTF-8
    double seconds = 0.0; ///< its length
};

/// A successful reply's content.
using Result = std::variant<std::monostate, SettingValues, Devices, Status, RecordingStarted,
                            RecordingStopped>;

/// The line replying to request `id` with `result` (`std::monostate` writes `null`).
[[nodiscard]] std::string resultLine(std::int64_t id, const Result& result);

/// The line replying with `error`. JSON-RPC requires an `id`, so one that couldn't be read is
/// written as `null`.
[[nodiscard]] std::string errorLine(const RpcError& error);

/// Event: the audio service is ready for commands. Sent once; only `log` events come before it.
struct Ready {
    std::string version;         ///< the program's version, e.g. "0.1.0"
    std::size_t maxLineBytes{0}; ///< the longest line it reads (`pipe::maxLineBytes`)
};

/// Event: a line for the log ("debug", "info", "warning" or "error").
struct LogLine {
    std::string level;
    std::string message;
    /// The line says a lasting problem has begun, which `Problems` events list while it lasts.
    /// Other warnings and errors are one-off: something happened, and that's all.
    bool problem = false;
};

/// Event: the keys sounding right now changed.
struct ActiveKeys {
    std::vector<int> keys; ///< MIDI note numbers, lowest first
};

/// A note played, with its velocity.
struct PlayedNote {
    int key = 0;           ///< MIDI note number
    double velocity = 0.0; ///< 0-1: the MIDI velocity over 127
};

/// Event: notes were played, from any source (a MIDI keyboard or the screen), oldest first. Sent
/// with the other live events, a few dozen times a second while notes are played.
struct NotesPlayed {
    std::vector<PlayedNote> notes;
};

/// Event: the sustain pedal went down or came up, from any source: a MIDI pedal or the screen.
struct PedalState {
    bool down = false;
};

/// Event: the output level, a few dozen times a second while anything sounds.
struct Level {
    double peak = 0.0; ///< the loudest sample since the last one, 0 to 1 (more when clipping)
};

/// Event: settings changed (from any client, or after devices reopened). Holds every setting.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct SettingsChanged {
    SettingValues values;
};

/// A problem that lasts until something changes, e.g. no MIDI input plugged in.
struct Problem {
    std::string level;   ///< "warning" or "error"
    std::string message; ///< what's wrong, for people
    /// Equal when the level and the message are.
    friend bool operator==(const Problem&, const Problem&) = default;
};

/// Event: the lasting problems changed (one began or ended). Holds every one true now, the most
/// serious first; empty when all's well. Until the first one, there are none.
struct Problems {
    std::vector<Problem> problems;
};

/// A point on the soundboard's plane, in metres: x across the keyboard from the spine (the bass
/// side), y along the strings, away from where they start; the board's front edge is y = 0.
struct BoardPoint {
    double x = 0.0;
    double y = 0.0;
};

/// One of the soundboard's ribs, along its centre line.
struct BoardRib {
    BoardPoint from;
    BoardPoint to;
};

/// Where one key's strings lie on the soundboard.
struct BoardKey {
    BoardPoint start;        ///< their front end, where they start to speak
    BoardPoint bridge;       ///< where they meet their bridge
    bool bassBridge = false; ///< on the bass bridge, not the treble one
    bool onBoard = false;    ///< the bridge point is inside the board's outline
};

/// Event: the soundboard laid out, from its settings and the strings' lengths. Sent with the first
/// `settings` event, and after a change to the board's settings or the strings' lengths.
struct Soundboard {
    std::vector<BoardPoint> outline; ///< a closed polygon: the last point joins the first
    bool outlineCrosses = false;     ///< the outline crosses itself, which no board can
    std::vector<BoardRib> ribs;
    double ribWidth = 0.0;      ///< metres
    std::vector<BoardKey> keys; ///< every key, A0 first
};

/// Event: the soundboard's modes. "solving" as soon as the board changes (with the
/// `soundboard` event), then "solved", or "unsolvable" for a board that can't be (an outline that
/// crosses itself, or leaves no board inside). A board changed again while solving is solved
/// again; only the latest is told.
struct SoundboardModes {
    std::string state;          ///< "solving", "solved" or "unsolvable"
    double cutoff = 0.0;        ///< Hz: the rib cutoff, once solved
    double upTo = 0.0;          ///< Hz: what the modes are solved up to: the cutoff, or lower
    std::size_t count = 0;      ///< how many modes there are below it
    std::vector<double> lowest; ///< the lowest few, in Hz
    double seconds = 0.0;       ///< how long solving took
};

/// Something the audio service tells the web server without being asked.
using Event = std::variant<Ready, LogLine, ActiveKeys, NotesPlayed, PedalState, Level, Load,
                           SettingsChanged, Devices, Problems, Soundboard, SoundboardModes>;

/// The line for `event`: a JSON-RPC notification whose method is the event's name ("ready",
/// "log", "keys", "played", "level", "load", "settings", "devices", "problems", "soundboard"
/// or "soundboardModes").
[[nodiscard]] std::string eventLine(const Event& event);

} // namespace pianolab::pipe
