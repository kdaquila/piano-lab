#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/live/audio_core.hpp>
#include <pianolab/live/service.hpp>
#include <pianolab/logging/log.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/music_io/files.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pianolab::live {

// The settings library and the pipe use the same value types, so values pass straight through.
static_assert(std::is_same_v<settings::Values, pipe::SettingValues>);

namespace {

/// Why a command couldn't be carried out, for the error reply.
using Failure = std::string;

/// The `soundboard` event's line for the piano `settings` describe.
std::string soundboardLine(const settings::Settings& settings) {
    const auto layout = models::layOutSoundboard(settings.piano.soundboard, settings.piano.string);
    const auto point = [](models::BoardPoint p) { return pipe::BoardPoint{.x = p.x, .y = p.y}; };
    pipe::Soundboard event{.outline = {},
                           .outlineCrosses = layout.outlineCrosses,
                           .ribs = {},
                           .ribWidth = layout.ribWidth,
                           .keys = {}};
    event.outline.reserve(layout.outline.size());
    for (const auto p : layout.outline) {
        event.outline.push_back(point(p));
    }
    event.ribs.reserve(layout.ribs.size());
    for (const auto& rib : layout.ribs) {
        event.ribs.push_back({.from = point(rib.from), .to = point(rib.to)});
    }
    event.keys.reserve(layout.keys.size());
    for (const auto& key : layout.keys) {
        event.keys.push_back({.start = point(key.start),
                              .bridge = point(key.bridge),
                              .bassBridge = key.bassBridge,
                              .onBoard = key.onBoard});
    }
    return pipe::eventLine(event);
}

/// Starts solving the board's modes anew, and says so.
void solveBoard(const ServiceState& state, const ServiceHooks& hooks,
                std::vector<std::string>& lines) {
    hooks.solveBoard(state.settings);
    lines.push_back(pipe::eventLine(pipe::SoundboardModes{
        .state = "solving", .cutoff = 0.0, .upTo = 0.0, .count = 0, .lowest = {}, .seconds = 0.0}));
}

/// A command's outcome: the reply's result, or why it failed.
using Outcome = std::expected<pipe::Result, Failure>;

/// The pipe's name for a kind of setting.
std::string_view kindName(settings::Kind kind) {
    switch (kind) {
    case settings::Kind::Number:
        return "number";
    case settings::Kind::Text:
        return "text";
    case settings::Kind::TextList:
        return "textList";
    case settings::Kind::Curve:
        return "curve";
    }
    return "number";
}

/// Every setting described for the pipe.
std::vector<pipe::SettingInfo> schema() {
    std::vector<pipe::SettingInfo> infos;
    for (auto& info : settings::describeSettings()) {
        infos.push_back({.name = std::move(info.name),
                         .kind = std::string(kindName(info.kind)),
                         .min = info.min,
                         .max = info.max,
                         .unit = std::move(info.unit),
                         .description = std::move(info.description),
                         .defaultValue = std::move(info.defaultValue),
                         .integer = info.integer,
                         .restartsDevices = info.restartsDevices,
                         // Every one of the audio service's settings can change while it runs.
                         .startupOnly = false,
                         .replaces = info.replaces.empty()
                                         ? std::nullopt
                                         : std::optional(std::move(info.replaces))});
    }
    return infos;
}

/// The messages of `errors`, joined with "; ".
std::string joined(const std::vector<engine_core::Error>& errors) {
    std::string text;
    for (const auto& error : errors) {
        text += (text.empty() ? "" : "; ") + error.message;
    }
    return text;
}

/// Starts with `values` over the built-in settings (see `handleLine`): opens the devices, and adds
/// a `settings` event to `lines`. A value it can't use keeps the built-in one, with a warning: the
/// piano always starts.
Outcome initSettings(ServiceState& state, const ServiceHooks& hooks, const logging::Log& log,
                     const settings::Values& values, std::vector<std::string>& lines) {
    settings::Settings initial;
    for (const auto& [name, value] : values) {
        auto with = settings::withChanges(initial, settings::Values{{name, value}});
        if (with) {
            initial = std::move(*with);
        } else {
            logging::warning(log, "settings.init: {}; using the built-in value",
                             joined(with.error()));
        }
    }
    state.settings = std::move(initial);
    state.started = true;
    // The board first: the strings end on it, so the piano waits for it (a second or a few).
    const pipe::SoundboardModes modes = hooks.solveBoardNow(state.settings);
    hooks.restartDevices(state.settings);
    settings::Values after = settings::valuesOf(state.settings);
    lines.push_back(pipe::eventLine(pipe::SettingsChanged{.values = after}));
    lines.push_back(soundboardLine(state.settings));
    lines.push_back(pipe::eventLine(modes));
    return after;
}

/// True when `name` is one of the board's settings its modes don't depend on: how fast they die,
/// in the board and in the rim, and the lid. They reach the piano at once, on the board as it's
/// solved. (The rim's depth did until step 9.4, when the rim began to bend with the board.)
bool leavesModesAlone(std::string_view name) {
    return name == "soundboard.lossFactor" || name == "soundboard.rimLoss" ||
           name == "soundboard.lid";
}

/// True when setting `name` is one the soundboard's layout and modes come from: the board's own
/// (but those `leavesModesAlone`), and the strings' lengths.
bool laysOutSoundboard(std::string_view name) {
    return (name.starts_with("soundboard.") && !leavesModesAlone(name)) || name == "string.length";
}

/// Applies `changes` (see `handleLine`), adding a `settings` event to `lines` when anything
/// changed, and a `soundboard` event when that moved the board's layout.
Outcome changeSettings(ServiceState& state, const ServiceHooks& hooks,
                       const settings::Values& changes, std::vector<std::string>& lines) {
    auto changed = settings::withChanges(state.settings, changes);
    if (!changed) {
        return std::unexpected(joined(changed.error()));
    }
    const settings::Values before = settings::valuesOf(state.settings);
    settings::Values after = settings::valuesOf(*changed);
    if (after == before) {
        return after;
    }
    bool devices = false;
    bool piano = false;
    bool soundboard = false;
    for (const auto& info : settings::describeSettings()) {
        if (before.at(info.name) != after.at(info.name)) {
            soundboard = soundboard || laysOutSoundboard(info.name);
            // The board's own settings reach the piano playing once the new board is solved
            // (see `ServiceHooks::solveBoard`); until then it plays on the old one.
            if (!info.name.starts_with("soundboard.") || leavesModesAlone(info.name)) {
                (info.restartsDevices ? devices : piano) = true;
            }
        }
    }
    state.settings = std::move(*changed);
    if (devices) {
        hooks.restartDevices(state.settings); // builds the piano afresh, so it covers both
    } else if (piano) {
        hooks.changePiano(state.settings.piano);
    }
    lines.push_back(pipe::eventLine(pipe::SettingsChanged{.values = after}));
    if (soundboard) {
        lines.push_back(soundboardLine(state.settings));
        solveBoard(state, hooks, lines);
    }
    return after;
}

/// Carries out `command`.
Outcome carryOut(ServiceState& state, const ServiceHooks& hooks, const logging::Log& log,
                 const pipe::Command& command, std::vector<std::string>& lines) {
    if (const auto* init = std::get_if<pipe::InitSettings>(&command)) {
        if (state.started) {
            return std::unexpected(Failure("already started: settings.init comes only once"));
        }
        return initSettings(state, hooks, log, init->values, lines);
    }
    if (!state.started) {
        return std::unexpected(Failure("not started yet: waiting for settings.init"));
    }
    if (const auto* on = std::get_if<pipe::NoteOn>(&command)) {
        hooks.playNote(
            engine_core::NoteOn{.note = on->key, .velocity = static_cast<float>(on->velocity)});
        return pipe::Result{};
    }
    if (const auto* off = std::get_if<pipe::NoteOff>(&command)) {
        hooks.playNote(engine_core::NoteOff{.note = off->key});
        return pipe::Result{};
    }
    if (const auto* pedal = std::get_if<pipe::SustainPedal>(&command)) {
        hooks.playNote(engine_core::SustainPedal{.down = pedal->down});
        return pipe::Result{};
    }
    if (const auto* set = std::get_if<pipe::SetSettings>(&command)) {
        return changeSettings(state, hooks, set->values, lines);
    }
    if (std::holds_alternative<pipe::ListDevices>(command)) {
        return hooks.listDevices();
    }
    if (std::holds_alternative<pipe::StartRecording>(command)) {
        return hooks.startRecording()
            .transform([](const std::filesystem::path& file) -> pipe::Result {
                return pipe::RecordingStarted{.file = music_io::displayPath(file)};
            })
            .transform_error([](const engine_core::Error& error) { return error.message; });
    }
    if (std::holds_alternative<pipe::StopRecording>(command)) {
        return hooks.stopRecording()
            .transform([](const RecordingSummary& summary) -> pipe::Result {
                return pipe::RecordingStopped{.file = music_io::displayPath(summary.file),
                                              .seconds = summary.seconds};
            })
            .transform_error([](const engine_core::Error& error) { return error.message; });
    }
    return hooks.status();
}

} // namespace

pipe::SettingsSchema settingsSchema() {
    pipe::SettingsSchema result{.sections = {}, .settings = schema(), .presets = {}};
    for (auto& section : settings::describeSections()) {
        std::vector<pipe::RetiredSetting> retired;
        retired.reserve(section.retired.size());
        for (auto& old : section.retired) {
            retired.push_back({.name = std::move(old.name), .reason = std::move(old.reason)});
        }
        result.sections.push_back({.name = std::move(section.name),
                                   .about = std::move(section.about),
                                   .devices = section.devices,
                                   .notSettable = std::move(section.notSettable),
                                   .notSettableReason = std::move(section.notSettableReason),
                                   .retired = std::move(retired)});
    }
    for (auto& preset : settings::describePresets()) {
        result.presets.push_back({.name = std::move(preset.name),
                                  .title = std::move(preset.title),
                                  .about = std::move(preset.about),
                                  .values = std::move(preset.values)});
    }
    return result;
}

std::vector<std::string> handleLine(ServiceState& state, const ServiceHooks& hooks,
                                    const logging::Log& log, std::string_view line) {
    std::vector<std::string> lines;
    const auto request = pipe::readRequest(line);
    if (!request) {
        const auto& error = request.error();
        const bool notARequest = error.code == pipe::error_code::parseError ||
                                 error.code == pipe::error_code::invalidRequest;
        if (error.id || notARequest) {
            lines.push_back(pipe::errorLine(error));
        } else {
            logging::warning(log, "service pipe: ignored a notification: {}", error.message);
        }
        return lines;
    }

    std::vector<std::string> events;
    const Outcome outcome = carryOut(state, hooks, log, request->command, events);
    if (request->id) {
        lines.push_back(outcome ? pipe::resultLine(*request->id, *outcome)
                                : pipe::errorLine({.id = request->id,
                                                   .code = pipe::error_code::failed,
                                                   .message = outcome.error()}));
    } else if (!outcome) {
        logging::warning(log, "service pipe: {}", outcome.error());
    }
    lines.insert(lines.end(), std::make_move_iterator(events.begin()),
                 std::make_move_iterator(events.end()));
    return lines;
}

std::vector<int> heldNotes(const HeldKeys& keys) {
    std::vector<int> notes;
    for (std::size_t key = 0; key < engine_core::keyCount; ++key) {
        if ((keys.at(key / 64) >> (key % 64) & 1U) != 0) {
            notes.push_back(engine_core::lowestNote + static_cast<int>(key));
        }
    }
    return notes;
}

std::vector<pipe::Event> liveEvents(EventState& state, AudioLinks& links, double now) {
    std::vector<pipe::Event> events;
    const HeldKeys keys = heldKeys(links);
    if (keys != state.keys) {
        state.keys = keys;
        events.emplace_back(pipe::ActiveKeys{.keys = heldNotes(keys)});
    }
    if (auto played = takePlayed(links); !played.empty()) {
        pipe::NotesPlayed event;
        event.notes.reserve(played.size());
        for (const auto& note : played) {
            event.notes.push_back(
                {.key = note.note, .velocity = static_cast<double>(note.velocity)});
        }
        events.emplace_back(std::move(event));
    }
    if (const bool sustain = sustainDown(links); sustain != state.sustain) {
        state.sustain = sustain;
        events.emplace_back(pipe::PedalState{.down = sustain});
    }
    const float peak = takePeak(links);
    if (peak > 0.0F || state.levelSent) {
        events.emplace_back(pipe::Level{.peak = static_cast<double>(peak)});
        state.levelSent = peak > 0.0F;
    }
    if (!state.loadTakenAt) {
        // Start the first interval clean: drop what built up before anyone was counting.
        static_cast<void>(takeLoad(links));
        state.loadTakenAt = now;
    } else if (now - *state.loadTakenAt >= loadInterval) {
        const Load load = takeLoad(links);
        state.load = {.peak = load.peak, .average = load.average};
        state.loadTakenAt = now;
        // No blocks timed means no audio is running (no output open): there's no load to show.
        if (load.peak > 0.0 || load.average > 0.0) {
            events.emplace_back(state.load);
        }
    }
    return events;
}

std::filesystem::path recordingPath(const std::filesystem::path& folder, std::string_view stamp) {
    const auto named = [&](std::string_view suffix) {
        const std::string name = std::format("piano-lab {}{}.wav", stamp, suffix);
        return folder / std::filesystem::path(std::u8string(name.begin(), name.end()));
    };
    std::filesystem::path path = named("");
    std::error_code error;
    for (int copy = 2; std::filesystem::exists(path, error) && copy < 1'000; ++copy) {
        path = named(std::format(" ({})", copy));
    }
    return path;
}

} // namespace pianolab::live
