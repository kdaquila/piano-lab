// The audio service's main-thread logic, driven line by line as the web server would drive it,
// with stand-ins for the devices: commands, replies, setting changes and saving, events, and the
// pipe's line splitting.

#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/live/audio_core.hpp>
#include <pianolab/live/pipe_io.hpp>
#include <pianolab/live/recorder.hpp>
#include <pianolab/live/service.hpp>
#include <pianolab/logging/log.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/music_io/files.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ec = pianolab::engine_core;
namespace fs = std::filesystem;
namespace lg = pianolab::logging;
namespace live = pianolab::live;
namespace pipe = pianolab::pipe;
namespace settings = pianolab::settings;

namespace {

/// What the stand-in devices were asked to do.
struct Calls {
    std::vector<ec::NoteEvent> notes;
    std::vector<pianolab::models::PianoConfig> pianos;
    std::vector<settings::Settings> restarts;
    std::vector<settings::Settings> boards;    ///< the boards asked to be solved
    std::vector<settings::Settings> solvedNow; ///< the boards solved before the piano plays
    bool recording = false;
};

/// Stand-in devices that record what they're asked into `calls`.
live::ServiceHooks fakeHooks(Calls& calls) {
    return {
        .playNote = [&calls](const ec::NoteEvent& event) { calls.notes.push_back(event); },
        .changePiano =
            [&calls](const pianolab::models::PianoConfig& piano) { calls.pianos.push_back(piano); },
        .restartDevices =
            [&calls](const settings::Settings& changed) { calls.restarts.push_back(changed); },
        .listDevices =
            [] {
                return pipe::Devices{.audio = {{.type = "ASIO", .outputs = {"Focusrite"}}},
                                     .midi = {"Digital Piano"}};
            },
        .status =
            [&calls] {
                pipe::Status status;
                status.recording = calls.recording;
                return status;
            },
        .startRecording = [&calls] -> std::expected<fs::path, ec::Error> {
            if (calls.recording) {
                return std::unexpected(ec::Error{"already recording"});
            }
            calls.recording = true;
            return fs::path("take.wav");
        },
        .stopRecording = [&calls] -> std::expected<live::RecordingSummary, ec::Error> {
            if (!calls.recording) {
                return std::unexpected(ec::Error{"nothing is being recorded"});
            }
            calls.recording = false;
            return live::RecordingSummary{.file = "take.wav", .seconds = 2.5};
        },
        .solveBoardNow =
            [&calls](const settings::Settings& asked) {
                CHECK(calls.restarts.empty()); // before the devices open: the piano waits for it
                calls.solvedNow.push_back(asked);
                return pipe::SoundboardModes{.state = "solved",
                                             .cutoff = 1500.0,
                                             .upTo = 1500.0,
                                             .count = 2,
                                             .lowest = {80.0, 110.0},
                                             .seconds = 2.0};
            },
        .solveBoard = [&calls](const settings::Settings& asked) { calls.boards.push_back(asked); },
    };
}

/// One message a test log received.
struct Logged {
    lg::LogLevel level;
    std::string message;
};

/// A log that collects messages into `into`.
lg::Log collectingLog(std::vector<Logged>& into) {
    return {.write = [&into](lg::LogLevel level, std::string_view message) {
        into.push_back({.level = level, .message = std::string(message)});
    }};
}

/// An empty folder for one test's files, under the system's temporary folder.
fs::path scratchFolder(std::string_view name) {
    const fs::path folder = fs::temp_directory_path() / "piano-lab-service-tests" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

/// Everything one test drives: the service's state, its stand-in devices and its log.
struct Service {
    live::ServiceState state;
    Calls calls;
    live::ServiceHooks hooks = fakeHooks(calls);
    std::vector<Logged> logged;
    lg::Log log = collectingLog(logged);

    /// A service, started with the built-in settings unless `started` is false. Starting opens the
    /// devices, which `calls` doesn't count.
    explicit Service(bool started = true) {
        if (started) {
            REQUIRE(
                send(R"({"jsonrpc":"2.0","id":0,"method":"settings.init","params":{}})").size() ==
                4);
            calls = {};
        }
    }
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;
    Service(Service&&) = delete;
    Service& operator=(Service&&) = delete;
    ~Service() = default;

    /// The lines the service writes for `line`.
    std::vector<std::string> send(std::string_view line) {
        return live::handleLine(state, hooks, log, line);
    }
};

} // namespace

TEST_CASE("notes from the screen are played, with no reply") {
    Service service;
    CHECK(service.send(R"({"jsonrpc":"2.0","method":"note.on","params":{"key":60,"velocity":0.5}})")
              .empty());
    CHECK(service.send(R"({"jsonrpc":"2.0","method":"note.off","params":{"key":60}})").empty());
    REQUIRE(service.calls.notes.size() == 2);
    const auto* on = std::get_if<ec::NoteOn>(&service.calls.notes[0]);
    REQUIRE(on != nullptr);
    CHECK(on->note == 60);
    CHECK(on->velocity == 0.5F);
    CHECK(std::holds_alternative<ec::NoteOff>(service.calls.notes[1]));
}

TEST_CASE("the sustain pedal from the screen is played, with no reply") {
    Service service;
    CHECK(service.send(R"({"jsonrpc":"2.0","method":"pedal","params":{"down":true}})").empty());
    REQUIRE(service.calls.notes.size() == 1);
    const auto* pedal = std::get_if<ec::SustainPedal>(&service.calls.notes[0]);
    REQUIRE(pedal != nullptr);
    CHECK(pedal->down);
}

TEST_CASE("settings.init starts with the settings given, and opens the devices") {
    Service service(false);
    const auto lines = service.send(R"({"jsonrpc":"2.0","id":1,"method":"settings.init","params":)"
                                    R"({"string.gain":0.5,"midi.inputs":["Pads"]}})");
    REQUIRE(lines.size() == 4);
    CHECK(lines[0].starts_with(R"({"jsonrpc":"2.0","id":1,"result":{)"));
    CHECK(lines[0].contains(R"("string.gain":0.5)"));
    CHECK(lines[0].contains(R"("tuning.a4Hz":440)")); // the rest are the built-in values
    CHECK(lines[1].starts_with(R"({"jsonrpc":"2.0","method":"settings","params":{"values":{)"));
    CHECK(lines[2].starts_with(R"({"jsonrpc":"2.0","method":"soundboard","params":{"outline":[)"));
    CHECK(lines[3] ==
          R"({"jsonrpc":"2.0","method":"soundboardModes","params":{"state":"solved","cutoff":1500,)"
          R"("upTo":1500,"count":2,"lowest":[80,110],"seconds":2}})");
    REQUIRE(service.calls.solvedNow.size() == 1);
    CHECK(service.calls.solvedNow[0].piano.string.gain == 0.5);
    CHECK(service.calls.boards.empty()); // solved already
    REQUIRE(service.calls.restarts.size() == 1);
    CHECK(service.calls.restarts[0].piano.string.gain == 0.5);
    CHECK(service.calls.restarts[0].midi.inputs == std::vector<std::string>{"Pads"});
    CHECK(service.state.started);

    // Only once.
    CHECK(service.send(R"({"jsonrpc":"2.0","id":2,"method":"settings.init","params":{}})") ==
          std::vector<std::string>{R"({"jsonrpc":"2.0","id":2,"error":{"code":-32000,"message":)"
                                   R"("already started: settings.init comes only once"}})"});
    CHECK(service.calls.restarts.size() == 1);
}

TEST_CASE("until settings.init, nothing else is done and no device is opened") {
    Service service(false);
    CHECK(service.send(R"({"jsonrpc":"2.0","id":1,"method":"status"})") ==
          std::vector<std::string>{R"({"jsonrpc":"2.0","id":1,"error":{"code":-32000,"message":)"
                                   R"("not started yet: waiting for settings.init"}})"});
    CHECK(service.send(R"({"jsonrpc":"2.0","method":"note.on","params":{"key":60,"velocity":1}})")
              .empty());
    CHECK(service.calls.notes.empty());
    REQUIRE(service.logged.size() == 1);
    CHECK(service.logged[0].message.contains("waiting for settings.init"));
}

TEST_CASE("settings.init keeps the built-in value for one it can't use, and starts anyway") {
    Service service(false);
    const auto lines = service.send(R"({"jsonrpc":"2.0","id":1,"method":"settings.init","params":)"
                                    R"({"string.gain":20,"tuning.a4Hz":442,"string.gian":1}})");
    REQUIRE(lines.size() == 4);
    CHECK(lines[0].contains(R"("string.gain":1)")); // the built-in value
    CHECK(lines[0].contains(R"("tuning.a4Hz":442)"));
    CHECK(service.state.started);
    REQUIRE(service.calls.restarts.size() == 1);
    CHECK(service.calls.restarts[0].piano.tuning.a4Hz == 442.0);
    std::vector<std::string> warnings;
    for (const auto& line : service.logged) {
        if (line.level == lg::LogLevel::Warning) {
            warnings.push_back(line.message);
        }
    }
    CHECK(warnings ==
          std::vector<std::string>{
              "settings.init: string.gain: 20 is outside 0.001-10; using the built-in value",
              "settings.init: unknown setting 'string.gian'; using the built-in value"});
}

TEST_CASE("a piano setting changes the playing piano") {
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":{"string.gain":0.5}})");
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].starts_with(R"({"jsonrpc":"2.0","id":3,"result":{)"));
    CHECK(lines[1].starts_with(R"({"jsonrpc":"2.0","method":"settings","params":{"values":{)"));
    CHECK(lines[1].contains(R"("string.gain":0.5)"));
    REQUIRE(service.calls.pianos.size() == 1);
    CHECK(service.calls.pianos[0].string.gain == 0.5);
    CHECK(service.calls.restarts.empty());
}

TEST_CASE("a change to the board or the strings' lengths lays the soundboard out again") {
    for (const auto* change : {R"({"soundboard.ribs":12})", R"({"string.length":[[21,1500]]})"}) {
        INFO(change);
        Service service;
        const auto lines = service.send(
            std::string(R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":)") + change +
            "}");
        REQUIRE(lines.size() == 4);
        CHECK(lines[2].starts_with(R"({"jsonrpc":"2.0","method":"soundboard","params":{)"));
        CHECK(lines[2].contains(R"("keys":[{"start":{"x":)"));
        CHECK(lines[3].contains(R"("state":"solving")"));
        CHECK(service.calls.boards.size() == 1); // solved again
        CHECK(service.calls.restarts.empty());
    }
}

TEST_CASE("the board's own settings leave the playing piano as it is until the board is solved") {
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":{"soundboard.width":1300}})");
    REQUIRE(lines.size() == 4);
    CHECK(service.calls.pianos.empty());
    CHECK(service.calls.restarts.empty());
}

TEST_CASE("the board's loss factor changes the playing piano at once, without solving the board") {
    // Its modes don't depend on how fast they die.
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":{"soundboard.lossFactor":0.05}})");
    CHECK(lines.size() == 2); // the reply and the settings
    REQUIRE(service.calls.pianos.size() == 1);
    CHECK(service.calls.pianos[0].soundboard.lossFactor == 0.05);
    CHECK(service.calls.boards.empty());
    CHECK(service.calls.restarts.empty());
}

TEST_CASE("the rim's loss factor changes the playing piano at once, without solving the board") {
    // How fast the rim loses a mode's energy doesn't change the modes.
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":{"soundboard.rimLoss":0.1}})");
    CHECK(lines.size() == 2); // the reply and the settings
    REQUIRE(service.calls.pianos.size() == 1);
    CHECK(service.calls.pianos[0].soundboard.rimLoss == 0.1);
    CHECK(service.calls.boards.empty());
    CHECK(service.calls.restarts.empty());
}

TEST_CASE("a change that doesn't move the board sends no soundboard") {
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":3,"method":"settings.set","params":{"string.gain":0.5}})");
    CHECK(lines.size() == 2); // the reply and the settings
    CHECK(service.calls.boards.empty());
}

TEST_CASE("a device setting reopens the devices") {
    Service service;
    const auto lines = service.send(R"({"jsonrpc":"2.0","id":4,"method":"settings.set","params":)"
                                    R"({"midi.inputs":["Digital Piano"],"string.gain":0.5}})");
    REQUIRE(lines.size() == 2);
    REQUIRE(service.calls.restarts.size() == 1);
    CHECK(service.calls.restarts[0].midi.inputs == std::vector<std::string>{"Digital Piano"});
    CHECK(service.calls.restarts[0].piano.string.gain == 0.5); // the new devices get the new piano
    CHECK(service.calls.pianos.empty());
}

TEST_CASE("bad setting changes are rejected whole, and nothing changes") {
    Service service;
    const auto lines =
        service.send(R"({"jsonrpc":"2.0","id":5,"method":"settings.set","params":)"
                     R"({"string.gain":0.5,"string.releaseT60":100,"string.gian":1}})");
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == R"({"jsonrpc":"2.0","id":5,"error":{"code":-32000,"message":)"
                      R"("string.releaseT60: 100 s is outside 0.01-30 s; )"
                      R"(unknown setting 'string.gian'"}})");
    CHECK(service.calls.pianos.empty());
    CHECK(service.state.settings.piano.string.gain == pianolab::models::StringConfig{}.gain);
}

TEST_CASE("setting a value it already has changes nothing") {
    Service service;
    const auto lines = service.send(
        R"({"jsonrpc":"2.0","id":6,"method":"settings.set","params":{"tuning.a4Hz":440}})");
    REQUIRE(lines.size() == 1); // the reply, but no settings event
    CHECK(service.calls.pianos.empty());
}

TEST_CASE("devices, status and recordings are answered from the devices side") {
    Service service;
    CHECK(service.send(R"({"jsonrpc":"2.0","id":7,"method":"devices.list"})") ==
          std::vector<std::string>{R"({"jsonrpc":"2.0","id":7,"result":{"audio":[{"type":"ASIO",)"
                                   R"("outputs":["Focusrite"]}],"midi":["Digital Piano"]}})"});
    CHECK(service.send(R"({"jsonrpc":"2.0","id":8,"method":"recording.start"})") ==
          std::vector<std::string>{R"({"jsonrpc":"2.0","id":8,"result":{"file":"take.wav"}})"});
    CHECK(service.send(R"({"jsonrpc":"2.0","id":9,"method":"recording.start"})") ==
          std::vector<std::string>{
              R"({"jsonrpc":"2.0","id":9,"error":{"code":-32000,"message":"already recording"}})"});
    CHECK(service.send(R"({"jsonrpc":"2.0","id":10,"method":"status"})")[0].contains(
        R"("recording":true)"));
    CHECK(service.send(R"({"jsonrpc":"2.0","id":11,"method":"recording.stop"})") ==
          std::vector<std::string>{
              R"({"jsonrpc":"2.0","id":11,"result":{"file":"take.wav","seconds":2.5}})"});
}

TEST_CASE("lines that aren't requests get an error reply; bad notifications are logged") {
    Service service;
    const auto broken = service.send("hello");
    REQUIRE(broken.size() == 1);
    CHECK(broken[0].starts_with(R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,)"));

    CHECK(service.send(R"({"jsonrpc":"2.0","method":"note.on","params":{"key":"C4"}})").empty());
    REQUIRE(service.logged.size() == 1);
    CHECK(service.logged[0].level == lg::LogLevel::Warning);
    CHECK(service.calls.notes.empty());
}

TEST_CASE("keys and level events report what the audio side published") {
    auto links = live::makeAudioLinks(1);
    live::EventState state;
    CHECK(live::liveEvents(state, *links, 0.0).empty());

    links->heldKeys[0].store((std::uint64_t{1} << 39U) | (std::uint64_t{1} << 43U)); // C4, E4
    links->peak.store(0.25F);
    const auto events = live::liveEvents(state, *links, 0.1);
    REQUIRE(events.size() == 2);
    CHECK(std::get<pipe::ActiveKeys>(events[0]).keys == std::vector<int>{60, 64});
    CHECK(std::get<pipe::Level>(events[1]).peak == 0.25);

    // Nothing new: one level at 0 to say it fell silent, then nothing at all.
    const auto quiet = live::liveEvents(state, *links, 0.2);
    REQUIRE(quiet.size() == 1);
    CHECK(std::get<pipe::Level>(quiet[0]).peak == 0.0);
    CHECK(live::liveEvents(state, *links, 0.3).empty());
}

TEST_CASE("a played event reports each note played, once") {
    auto links = live::makeAudioLinks(1);
    live::EventState state;
    CHECK(live::liveEvents(state, *links, 0.0).empty());

    REQUIRE(links->played.tryPush({.note = 60, .velocity = 0.5F}));
    REQUIRE(links->played.tryPush({.note = 67, .velocity = 1.0F}));
    const auto events = live::liveEvents(state, *links, 0.1);
    REQUIRE(events.size() == 1);
    const auto& played = std::get<pipe::NotesPlayed>(events[0]).notes;
    REQUIRE(played.size() == 2);
    CHECK(played[0].key == 60);
    CHECK(played[0].velocity == 0.5);
    CHECK(played[1].key == 67);
    CHECK(live::liveEvents(state, *links, 0.2).empty());
}

TEST_CASE("a pedal event reports the sustain pedal as it changes") {
    auto links = live::makeAudioLinks(1);
    live::EventState state;
    CHECK(live::liveEvents(state, *links, 0.0).empty());

    links->sustain.store(true);
    const auto down = live::liveEvents(state, *links, 0.1);
    REQUIRE(down.size() == 1);
    CHECK(std::get<pipe::PedalState>(down[0]).down);
    CHECK(live::liveEvents(state, *links, 0.2).empty());

    links->sustain.store(false);
    const auto up = live::liveEvents(state, *links, 0.3);
    REQUIRE(up.size() == 1);
    CHECK_FALSE(std::get<pipe::PedalState>(up[0]).down);
}

TEST_CASE("the load is reported once a second, and kept for status") {
    auto links = live::makeAudioLinks(1);
    live::EventState state;
    live::timeBlock(*links, 480, 48'000.0, 0.009); // before the first call: not counted
    CHECK(live::liveEvents(state, *links, 5.0).empty());

    live::timeBlock(*links, 480, 48'000.0, 0.002);
    CHECK(live::liveEvents(state, *links, 5.5).empty()); // not a second yet
    live::timeBlock(*links, 480, 48'000.0, 0.004);
    const auto events = live::liveEvents(state, *links, 6.0);
    REQUIRE(events.size() == 1);
    const auto& load = std::get<pipe::Load>(events[0]);
    CHECK(load.peak == Catch::Approx(0.4));
    CHECK(load.average == Catch::Approx(0.3));
    CHECK(state.load.peak == load.peak);

    // No blocks at all since (no output open): nothing to report, and status says 0.
    CHECK(live::liveEvents(state, *links, 6.5).empty());
    CHECK(live::liveEvents(state, *links, 7.0).empty());
    CHECK(state.load.peak == 0.0);
    CHECK(state.load.average == 0.0);
}

TEST_CASE("held keys map to MIDI notes across the whole keyboard") {
    CHECK(live::heldNotes({}).empty());
    CHECK(live::heldNotes({1, std::uint64_t{1} << (87U - 64U)}) == std::vector<int>{21, 108});
}

TEST_CASE("recordings never replace an earlier one") {
    const fs::path folder = scratchFolder("recordings");
    const auto first = live::recordingPath(folder, "2026-11-27 15-04-32");
    CHECK(first.filename() == "piano-lab 2026-11-27 15-04-32.wav");
    REQUIRE(pianolab::music_io::writeBytes(first, {}));
    const auto second = live::recordingPath(folder, "2026-11-27 15-04-32");
    CHECK(second.filename() == "piano-lab 2026-11-27 15-04-32 (2).wav");
}

TEST_CASE("stdin is split into lines, whatever pieces it arrives in") {
    live::LineSplitter splitter;
    CHECK(live::splitLines(splitter, R"({"a":)").empty());
    CHECK(live::splitLines(splitter, "1}\r\n\n{\"b\":2}\n{\"c\"") ==
          std::vector<std::string>{R"({"a":1})", R"({"b":2})"});
    CHECK(live::splitLines(splitter, ":3}\n") == std::vector<std::string>{R"({"c":3})"});
}

TEST_CASE("the web server's copy of the settings schema is the one the program prints") {
    const auto bytes = pianolab::music_io::readBytes(PIANOLAB_SETTINGS_SCHEMA_FIXTURE);
    REQUIRE(bytes);
    std::string copy(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    while (!copy.empty() && (copy.back() == '\n' || copy.back() == '\r')) {
        copy.pop_back();
    }
    INFO("if the settings changed, copy the output of 'piano-lab-audio schema' to "
         << PIANOLAB_SETTINGS_SCHEMA_FIXTURE);
    CHECK(copy == pipe::schemaText(live::settingsSchema()));
}

TEST_CASE("an over-long line is cut short, so it's rejected without unbounded memory") {
    live::LineSplitter splitter;
    const std::string chunk(pipe::maxLineBytes / 2, 'x');
    for (int index = 0; index < 5; ++index) {
        CHECK(live::splitLines(splitter, chunk).empty());
    }
    CHECK(splitter.partial.size() == pipe::maxLineBytes + 1);
    const auto lines = live::splitLines(splitter, "y\n{}\n");
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].size() == pipe::maxLineBytes + 1);
    CHECK(pipe::readRequest(lines[0]).error().message == "line too long");
    CHECK(lines[1] == "{}");
}
