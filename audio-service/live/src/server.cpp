// The audio service's JUCE side: thin adapters from JUCE's device callbacks to the JUCE-free audio
// core, the devices behind the service's hooks, and the main loop. JUCE requires inheritance for
// its callbacks; nothing else sees it.

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/live/audio_core.hpp>
#include <pianolab/live/board_solver.hpp>
#include <pianolab/live/devices.hpp>
#include <pianolab/live/monitor.hpp>
#include <pianolab/live/pipe_io.hpp>
#include <pianolab/live/problems.hpp>
#include <pianolab/live/recorder.hpp>
#include <pianolab/live/server.hpp>
#include <pianolab/live/service.hpp>
#include <pianolab/logging/log.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/music_io/files.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace pianolab::live {

namespace {

/// The vector instructions this CPU lets the engine use. Standard C++ can't ask, so the engine
/// is told (see `engine_core::VectorUnit`).
engine_core::VectorUnit cpuVectorUnit() {
    return juce::SystemStats::hasAVX2() ? engine_core::VectorUnit::Avx2
                                        : engine_core::VectorUnit::Plain;
}

/// How often the main loop sends events, saves and checks for a stop, in milliseconds: about 30
/// times a second, enough for a smooth level meter.
constexpr int eventIntervalMs = 33;

/// How long to wait before trying again to open a MIDI input that wouldn't open, in seconds. The
/// wait doubles after each failure, up to `maxMidiRetrySeconds`.
constexpr double firstMidiRetrySeconds = 1.0;
/// The longest wait between tries to open a MIDI input, in seconds.
constexpr double maxMidiRetrySeconds = 30.0;

/// JUCE text as UTF-8.
std::string utf8(const juce::String& text) {
    return text.toStdString();
}

/// UTF-8 text as JUCE text.
juce::String juceText(const std::string& text) {
    return juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

/// Plays the audio core through a JUCE audio device: renders the two ears, left to the first
/// output channel and right to the second (and on, alternating, to any more); a one-channel device
/// gets their mean.
class AudioCallback final : public juce::AudioIODeviceCallback {
public:
    /// An adapter for the audio core whose shared side is `links`, playing the piano `piano`
    /// (the user's settings, validated once the device's sample rate is known) on the board
    /// `board` (its modes, solved; nothing if it can't be) and logging device changes.
    AudioCallback(AudioLinks& links, models::PianoConfig piano,
                  std::shared_ptr<const models::BoardModes> board, const logging::Log& log)
        : links(links), piano(piano), board(std::move(board)), log(log) {}

    /// The piano, and its board, to build the next time the device starts. On the main thread;
    /// the piano already playing takes new settings through `AudioLinks::keyboards`.
    void setPiano(const models::PianoConfig& newPiano,
                  std::shared_ptr<const models::BoardModes> newBoard) {
        const std::scoped_lock lock(pianoMutex);
        piano = newPiano;
        board = std::move(newBoard);
    }

    /// Before audio starts (not on the audio thread): builds the piano for the device's sample
    /// rate and scratch space for its block size. May allocate.
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override {
        models::PianoConfig config;
        std::shared_ptr<const models::BoardModes> modes;
        {
            const std::scoped_lock lock(pianoMutex);
            config = piano;
            modes = board;
        }
        config.render.sampleRate = device->getCurrentSampleRate();
        config.render.vectorUnit = cpuVectorUnit();
        const auto validated = models::validate(config);
        for (const auto& problem : validated.errors) {
            logging::warning(log, "{}", problem.message);
        }
        state.emplace(makeAudioState(validated.config, modes.get()));
        sampleRate = device->getCurrentSampleRate();
        const auto room =
            static_cast<std::size_t>(std::max(device->getCurrentBufferSizeSamples(), 1));
        left.assign(room, 0.0F);
        right.assign(room, 0.0F);
        const int blockSize = device->getCurrentBufferSizeSamples();
        logging::info(log, "audio: {} ({}), {} Hz, {}-sample blocks ({:.1f} ms)",
                      utf8(device->getName()), utf8(device->getTypeName()),
                      engine_core::formatValue(device->getCurrentSampleRate()), blockSize,
                      1000.0 * blockSize / device->getCurrentSampleRate());
    }

    /// On the audio thread: renders the next block, the left channel into the device's first
    /// output and the right into its second (any more alternate); a device with one output gets
    /// the two mixed.
    void audioDeviceIOCallbackWithContext(
        const float* const* /*inputChannelData*/, int /*numInputChannels*/,
        float* const* outputChannelData, int numOutputChannels, int numSamples,
        const juce::AudioIODeviceCallbackContext& /*context*/) override {
        const auto samples = static_cast<std::size_t>(std::max(numSamples, 0));
        const std::span outputs(outputChannelData, static_cast<std::size_t>(numOutputChannels));
        if (!state || left.empty()) {
            for (float* channel : outputs) {
                if (channel != nullptr) {
                    std::fill_n(channel, samples, 0.0F);
                }
            }
            return;
        }
        const auto started = std::chrono::steady_clock::now();
        // A device may hand over more than it said it would; render in pieces that fit.
        for (std::size_t start = 0; start < samples; start += left.size()) {
            const std::size_t count = std::min(left.size(), samples - start);
            const engine_core::Stereo block{.left = std::span(left).first(count),
                                            .right = std::span(right).first(count)};
            processBlock(*state, links, block);
            if (outputs.size() == 1) {
                if (outputs[0] != nullptr) {
                    for (std::size_t i = 0; i < count; ++i) {
                        outputs[0][start + i] = 0.5F * (block.left[i] + block.right[i]);
                    }
                }
                continue;
            }
            for (std::size_t c = 0; c < outputs.size(); ++c) {
                if (outputs[c] != nullptr) {
                    std::ranges::copy(c % 2 == 0 ? block.left : block.right, outputs[c] + start);
                }
            }
        }
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        timeBlock(links, samples, sampleRate, took.count());
    }

    /// The device has stopped; nothing to do.
    void audioDeviceStopped() override {}

private:
    AudioLinks& links;
    std::mutex pianoMutex; ///< guards `piano` and `board`: the device may restart on another thread
    models::PianoConfig piano; ///< the user's piano; its sample rate comes from the device
    std::shared_ptr<const models::BoardModes> board; ///< its board's modes
    const logging::Log& log;
    std::optional<AudioState> state; ///< built when the device starts
    std::vector<float> left;         ///< the engine's output for one block, its left channel
    std::vector<float> right;        ///< and its right
    double sampleRate = 0.0;         ///< the device's, in hertz, for timing blocks
};

/// The clock MIDI time stamps use, in seconds.
double midiClockSeconds() {
    return juce::Time::getMillisecondCounterHiRes() * 0.001;
}

/// Passes one MIDI input's messages to the audio core, on that input's thread, keeping track of
/// the keys it holds down.
class MidiReceiver final : public juce::MidiInputCallback {
public:
    /// A receiver feeding input number `input` of `links`.
    MidiReceiver(AudioLinks& links, std::size_t input) : links(links), input(input) {}

    /// Called by JUCE for every complete message from the device.
    void handleIncomingMidiMessage(juce::MidiInput* /*source*/,
                                   const juce::MidiMessage& message) override {
        const std::span bytes(message.getRawData(),
                              static_cast<std::size_t>(message.getRawDataSize()));
        receiveMidi(links, input, held, bytes, message.getTimeStamp());
    }

    /// Lets go of the keys this input still holds down. Only once its device has stopped.
    void releaseKeys() { live::releaseKeys(links, input, held, midiClockSeconds()); }

private:
    AudioLinks& links;
    std::size_t input;
    HeldKeys held{}; ///< touched only on the input's thread, then once it has stopped
};

/// Every audio device type JUCE offers and its outputs, in JUCE's order, scanning for devices.
/// Logs them at the debug level, for reference.
std::vector<AudioDeviceType> audioDeviceTypes(juce::AudioDeviceManager& manager,
                                              const logging::Log& log) {
    std::vector<AudioDeviceType> types;
    for (auto* type : manager.getAvailableDeviceTypes()) {
        type->scanForDevices();
        const auto names = type->getDeviceNames(false);
        AudioDeviceType found{.name = utf8(type->getTypeName()),
                              .outputs = {},
                              .defaultOutput = static_cast<std::size_t>(
                                  std::max(type->getDefaultDeviceIndex(false), 0))};
        for (const auto& name : names) {
            found.outputs.push_back(utf8(name));
        }
        logging::debug(log, "audio device type {}: {}", found.name,
                       names.isEmpty() ? std::string("(no outputs)")
                                       : utf8(names.joinIntoString(", ")));
        types.push_back(std::move(found));
    }
    return types;
}

/// Opens the output named by `choice` at the sample rate and buffer size `audio` asks for (the
/// device's closest, if it can't do them), with no fallback. Returns JUCE's error text; empty
/// when it opened.
juce::String openAudioDevice(juce::AudioDeviceManager& manager, const AudioChoice& choice,
                             const settings::AudioSettings& audio) {
    // JUCE's own saved-state format is the one way to name the device type, device, rate and
    // buffer size in a single step.
    juce::XmlElement state("DEVICESETUP");
    state.setAttribute("deviceType", juceText(choice.type));
    state.setAttribute("audioOutputDeviceName", juceText(choice.output));
    state.setAttribute("audioDeviceRate", audio.sampleRate);
    if (audio.bufferSize > 0) {
        state.setAttribute("audioDeviceBufferSize", static_cast<int>(audio.bufferSize));
    }
    return manager.initialise(0, 2, &state, false);
}

/// Opens the audio output `settings` asks for, falling back to the defaults for anything it
/// can't (see `chooseAudioOutput`), and to the default output, at the same sample rate and buffer
/// size, if the chosen one won't open. A sample rate or buffer size the device can't do becomes
/// its closest one (JUCE's choice). Adds to `problems` each setting it couldn't follow, and a
/// device that wouldn't open; logs the rest. Returns whether any device opened. Sets `scanned` to
/// the device types it found, scanned while no device was open.
bool openAudio(juce::AudioDeviceManager& manager, const settings::AudioSettings& settings,
               const logging::Log& log, std::vector<AudioDeviceType>& scanned,
               std::vector<Problem>& problems) {
    const auto warn = [&problems](std::string message) {
        problems.push_back({.level = logging::LogLevel::Warning, .message = std::move(message)});
    };
    const auto fail = [&problems](std::string message) {
        problems.push_back({.level = logging::LogLevel::Error, .message = std::move(message)});
    };
    const auto validated = settings::validate(settings);
    for (const auto& problem : validated.errors) {
        warn(problem.message);
    }
    const settings::AudioSettings& audio = *validated.config;
    scanned = audioDeviceTypes(manager, log);
    const auto choice = chooseAudioOutput(audio, scanned);
    for (const auto& problem : choice.warnings) {
        warn(problem.message);
    }
    if (choice.type.empty()) {
        fail("no audio output found; running silently");
        return false;
    }

    juce::String problem = openAudioDevice(manager, choice, audio);
    if (manager.getCurrentAudioDevice() == nullptr) {
        // e.g. ASIO in use by another program: try the default output, at the same rate and
        // buffer size.
        scanned = audioDeviceTypes(manager, log);
        const auto fallback = chooseAudioOutput({}, scanned);
        const bool isDifferent = fallback.type != choice.type || fallback.output != choice.output;
        if (!fallback.type.empty() && isDifferent) {
            warn(std::format(R"(audio: "{}" ({}) couldn't be opened{}; trying "{}" ({}))",
                             choice.output, choice.type,
                             problem.isEmpty() ? std::string{} : ": " + utf8(problem),
                             fallback.output, fallback.type));
            problem = openAudioDevice(manager, fallback, audio);
        }
    }
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr) {
        fail(std::format("no audio output could be opened{}; running silently",
                         problem.isEmpty() ? std::string{} : ": " + utf8(problem)));
        return false;
    }
    if (problem.isNotEmpty()) {
        warn("audio output: " + utf8(problem));
    }
    if (device->getCurrentSampleRate() != audio.sampleRate) {
        logging::info(log, "audio: the device can't run at {} Hz; using its closest, {} Hz",
                      engine_core::formatValue(audio.sampleRate),
                      engine_core::formatValue(device->getCurrentSampleRate()));
    }
    if (audio.bufferSize > 0 &&
        device->getCurrentBufferSizeSamples() != static_cast<int>(audio.bufferSize)) {
        logging::info(log, "audio: the device can't use {}-sample buffers; using its closest, {}",
                      audio.bufferSize, device->getCurrentBufferSizeSamples());
    }
    return true;
}

/// Every MIDI input connected, in the system's order.
std::vector<MidiInputInfo> availableMidiInputs() {
    std::vector<MidiInputInfo> available;
    for (const auto& device : juce::MidiInput::getAvailableDevices()) {
        available.push_back({.id = utf8(device.identifier), .name = utf8(device.name)});
    }
    return available;
}

/// One open MIDI input: its device, slot and receiver.
struct OpenInput {
    OpenMidiInput info;
    std::unique_ptr<MidiReceiver> receiver; ///< outlives `input`, which calls it
    std::unique_ptr<juce::MidiInput> input;
};

/// Stops `input`, then lets go of any keys it held down, so none sticks.
void closeMidiInput(OpenInput& input) {
    input.input->stop();
    input.input.reset(); // its thread no longer calls the receiver
    input.receiver->releaseKeys();
}

/// Everything live that a device change rebuilds: the queues to and from the audio thread, the
/// recorder, the audio callback and the MIDI inputs, plus what the main loop last reported about
/// them. Built by `startRig`, stopped by `stopRig`. MIDI inputs also come and go on their own as
/// they're plugged in and out (`updateMidiInputs`).
struct Rig {
    std::unique_ptr<AudioLinks> links; ///< first, so it outlives everything using it
    std::unique_ptr<Recorder> recorder;
    std::unique_ptr<AudioCallback> callback;
    settings::MidiSettings midiSettings;     ///< which MIDI inputs to open
    std::vector<OpenInput> midi;             ///< the MIDI inputs open, in the order they opened
    std::size_t screenInput = maxMidiInputs; ///< the input queue for notes played on screen
    MonitorState monitor;
    EventState events;
    /// A keyboard with new settings, waiting for room in `links->keyboards`.
    std::optional<models::PianoKeyboard> pendingKeyboard;
};

/// Opens and closes MIDI inputs so the open ones are those `rig`'s settings choose out of
/// `available` (see `planMidiInputs`); inputs still chosen are left alone. Logs the inputs it
/// opens and closes, and sets `problems` to the MIDI problems true now: no inputs at all, a
/// `midi.inputs` name that isn't there, inputs that won't open or have no slot. Returns false if
/// an input couldn't be opened, so it's worth trying again later.
bool updateMidiInputs(Rig& rig, const std::vector<MidiInputInfo>& available,
                      const logging::Log& log, std::vector<Problem>& problems) {
    problems.clear();
    const auto warn = [&problems](std::string message) {
        problems.push_back({.level = logging::LogLevel::Warning, .message = std::move(message)});
    };
    if (available.empty()) {
        warn("no MIDI inputs found; plug in a keyboard to play");
    }
    std::vector<OpenMidiInput> open;
    open.reserve(rig.midi.size());
    for (const auto& input : rig.midi) {
        open.push_back(input.info);
    }
    const auto plan = planMidiInputs(rig.midiSettings, available, open, maxMidiInputs);
    for (const auto& problem : plan.warnings) {
        warn(problem.message);
    }
    for (const auto& closing : plan.close) {
        const auto input = std::ranges::find(rig.midi, closing, &OpenInput::info);
        if (input != rig.midi.end()) {
            closeMidiInput(*input);
            logging::info(log, "MIDI input closed: {}", closing.device.name);
            rig.midi.erase(input);
        }
    }
    bool allOpened = true;
    for (const auto& opening : plan.open) {
        auto receiver = std::make_unique<MidiReceiver>(*rig.links, opening.slot);
        auto input = juce::MidiInput::openDevice(juceText(opening.device.id), receiver.get());
        if (input == nullptr) {
            warn(std::format("MIDI input {} couldn't be opened; trying again later",
                             opening.device.name));
            allOpened = false;
            continue;
        }
        input->start();
        logging::info(log, "MIDI input: {}", opening.device.name);
        rig.midi.push_back(
            {.info = opening, .receiver = std::move(receiver), .input = std::move(input)});
    }
    for (const auto& device : plan.noSlot) {
        warn(std::format("MIDI input {} not opened: at most {} inputs can be open at once",
                         device.name, maxMidiInputs));
    }
    return allOpened;
}

/// Opens the audio device `settings` name and starts playing: the whole live side, from
/// scratch, with no MIDI inputs open yet (`updateMidiInputs` opens them). Sets `scanned` to the
/// audio device types found, and `problems` to the audio problems (see `openAudio`).
std::unique_ptr<Rig> startRig(juce::AudioDeviceManager& manager, const settings::Settings& settings,
                              std::shared_ptr<const models::BoardModes> board,
                              const logging::Log& log, std::vector<AudioDeviceType>& scanned,
                              std::vector<Problem>& problems) {
    auto rig = std::make_unique<Rig>();
    rig->midiSettings = settings.midi;
    rig->links = makeAudioLinks(maxMidiInputs + 1);
    rig->recorder = std::make_unique<Recorder>(*rig->links);
    rig->recorder->startThread(log);
    rig->callback =
        std::make_unique<AudioCallback>(*rig->links, settings.piano, std::move(board), log);
    problems.clear();
    if (openAudio(manager, settings.audio, log, scanned, problems)) {
        manager.addAudioCallback(rig->callback.get());
    }
    return rig;
}

/// Stops everything `rig` runs: the MIDI inputs, then audio, then any recording, which is
/// finished and logged. Its queues stay, for one last report.
void stopRig(juce::AudioDeviceManager& manager, Rig& rig, const logging::Log& log) {
    for (auto& input : rig.midi) {
        input.input->stop();
    }
    rig.midi.clear();
    manager.removeAudioCallback(rig.callback.get());
    manager.closeAudioDevice();
    if (rig.recorder->recording()) {
        if (const auto summary = rig.recorder->stop()) {
            logging::info(log, "recording finished: {} ({:.1f} s)",
                          music_io::displayPath(summary->file), summary->seconds);
        } else {
            logging::error(log, "recording lost: {}", summary.error().message);
        }
    }
    rig.recorder.reset();
}

/// Frees the keyboards the audio thread has finished with, then hands it the waiting keyboard, if
/// any, unless its queue is full (then it waits for the next try).
void flushKeyboard(Rig& rig) {
    while (rig.links->spentKeyboards.tryPop()) {
        // Each is freed here, on the main thread.
    }
    if (rig.pendingKeyboard && rig.links->keyboards.tryPush(std::move(*rig.pendingKeyboard))) {
        rig.pendingKeyboard.reset();
    }
}

/// The devices and what plays through them, for the service's hooks.
struct Live {
    juce::AudioDeviceManager manager;
    /// The devices, once `settings.init` has opened them. Hooks other than `restartDevices` and
    /// `listDevices` are only called after that.
    std::unique_ptr<Rig> rig;
    logging::Log log;
    logging::Log problemLog; ///< lasting problems, as each begins
    ProblemBoard problems;   ///< the lasting problems true now
    std::filesystem::path recordingsFolder;
    /// The MIDI inputs connected, as last seen: plugging in or out changes them.
    std::vector<MidiInputInfo> midiSeen;
    /// When to try again to open MIDI inputs that wouldn't open (on the MIDI clock), if any didn't.
    std::optional<double> midiRetryAt;
    /// How long to wait after the next failure, in seconds.
    double midiRetryDelay = firstMidiRetrySeconds;
    /// The audio device types, as last scanned: plugging MIDI inputs in or out doesn't scan them
    /// again, which would disturb the device playing.
    std::vector<AudioDeviceType> audioTypes;
    /// Calls `midiDevicesChanged` when MIDI inputs are plugged in or out, while it lives.
    juce::MidiDeviceListConnection midiWatch;
    /// Solves the soundboard's modes off the main thread (step 6.3).
    BoardSolver boardSolver;
    /// The piano playing, as last given, and its board's modes, as last solved (nothing for a
    /// board that can't be): a changed board keeps the old one playing until it's solved.
    models::PianoConfig piano;
    std::shared_ptr<const models::BoardModes> board;
};

/// The `soundboardModes` event for a board solved.
pipe::SoundboardModes modesEvent(const SolvedBoard& solved) {
    if (!solved.modes) {
        return {.state = "unsolvable",
                .cutoff = 0.0,
                .upTo = 0.0,
                .count = 0,
                .lowest = {},
                .seconds = solved.seconds};
    }
    const auto& frequencies = solved.modes->frequencies;
    constexpr std::size_t lowestShown = 8;
    return {.state = "solved",
            .cutoff = solved.modes->cutoff,
            .upTo = solved.modes->upTo,
            .count = frequencies.size(),
            .lowest = {frequencies.begin(),
                       frequencies.begin() +
                           static_cast<std::ptrdiff_t>(std::min(lowestShown, frequencies.size()))},
            .seconds = solved.seconds};
}

/// Logs what solving the board found, as `event` says.
void logSolved(const Live& live, const pipe::SoundboardModes& event) {
    if (event.state == "solved") {
        logging::info(live.log,
                      "soundboard solved: {} modes up to {:.0f} Hz (the rib cutoff {:.0f} Hz), in "
                      "{:.1f} s",
                      event.count, event.upTo, event.cutoff, event.seconds);
    } else {
        logging::warning(live.log,
                         "the soundboard can't be solved (its outline crosses itself or leaves no "
                         "board inside), so its strings end on its plain spruce");
    }
}

/// See `ServiceHooks::solveBoardNow`.
pipe::SoundboardModes solveBoardNow(Live& live, const settings::Settings& settings) {
    const auto start = std::chrono::steady_clock::now();
    auto modes = models::solveBoardModes(settings.piano.soundboard, settings.piano.string);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    live.board = modes ? std::make_shared<const models::BoardModes>(std::move(*modes)) : nullptr;
    const auto event =
        modesEvent(SolvedBoard{.request = 0, .modes = live.board, .seconds = took.count()});
    logSolved(live, event);
    return event;
}

/// The pipe's name for a problem's level.
std::string_view levelName(logging::LogLevel level) {
    return level == logging::LogLevel::Error ? "error" : "warning";
}

/// Sets `source`'s lasting problems to `now`: sends every problem in a `problems` event if that
/// changed, then logs those that began (in that order, so a client never sees a problem's log
/// line without the problem).
void setProblems(Live& live, ProblemSource source, std::vector<Problem> now) {
    const auto news = reportProblems(live.problems, source, std::move(now));
    if (news.all) {
        pipe::Problems event;
        for (const auto& problem : *news.all) {
            event.problems.push_back(
                {.level = std::string(levelName(problem.level)), .message = problem.message});
        }
        static_cast<void>(writeLine(pipe::eventLine(event)));
    }
    for (const auto& problem : news.begun) {
        logging::write(live.problemLog, problem.level, problem.message);
    }
}

/// See `ServiceHooks::playNote`.
void playNote(Live& live, const engine_core::NoteEvent& event) {
    receiveNote(*live.rig->links, live.rig->screenInput, event, midiClockSeconds());
}

/// See `ServiceHooks::changePiano`.
void changePiano(Live& live, const models::PianoConfig& piano) {
    live.piano = piano;
    Rig& rig = *live.rig;
    rig.callback->setPiano(piano, live.board);
    auto* device = live.manager.getCurrentAudioDevice();
    if (device == nullptr) {
        return; // nothing playing; the next device built uses the new settings
    }
    models::PianoConfig config = piano;
    config.render.sampleRate = device->getCurrentSampleRate();
    config.render.vectorUnit = cpuVectorUnit();
    const auto validated = models::validate(config);
    for (const auto& problem : validated.errors) {
        logging::warning(live.log, "{}", problem.message);
    }
    rig.pendingKeyboard = models::makePianoKeyboard(validated.config, live.board.get());
    flushKeyboard(rig);
}

/// Closes the devices, if they're open.
void closeRig(Live& live) {
    if (!live.rig) {
        return;
    }
    stopRig(live.manager, *live.rig, live.log);
    reportNews(live.rig->monitor, *live.rig->links, live.log); // the audio side's last moments
    live.rig.reset();
}

/// Opens and closes MIDI inputs to suit `available` (see `updateMidiInputs`). If one wouldn't
/// open, schedules another try, waiting longer each time; once all open, the wait starts over.
void syncMidiInputs(Live& live, const std::vector<MidiInputInfo>& available) {
    if (!live.rig) {
        return;
    }
    std::vector<Problem> problems;
    const bool allOpened = updateMidiInputs(*live.rig, available, live.log, problems);
    setProblems(live, ProblemSource::Midi, std::move(problems));
    if (allOpened) {
        live.midiRetryAt.reset();
        live.midiRetryDelay = firstMidiRetrySeconds;
        return;
    }
    live.midiRetryAt = midiClockSeconds() + live.midiRetryDelay;
    live.midiRetryDelay = std::min(live.midiRetryDelay * 2, maxMidiRetrySeconds);
}

/// From the main loop: tries again to open MIDI inputs that wouldn't open, once it's time.
void retryMidiInputs(Live& live) {
    if (live.midiRetryAt && midiClockSeconds() >= *live.midiRetryAt) {
        syncMidiInputs(live, availableMidiInputs());
    }
}

/// See `ServiceHooks::restartDevices`. Leaves `Live::midiSeen` alone, so a device change JUCE
/// hasn't reported yet is still announced when it does.
void restartDevices(Live& live, const settings::Settings& settings) {
    if (live.rig) {
        logging::info(live.log, "reopening the devices for the new settings");
        closeRig(live);
    }
    std::vector<Problem> audioProblems;
    live.piano = settings.piano;
    live.rig =
        startRig(live.manager, settings, live.board, live.log, live.audioTypes, audioProblems);
    setProblems(live, ProblemSource::Audio, std::move(audioProblems));
    live.midiRetryDelay = firstMidiRetrySeconds;
    syncMidiInputs(live, availableMidiInputs());
}

/// The devices as `devices.list` reports them: the audio device types `types` and the MIDI
/// inputs `midi`.
pipe::Devices devicesList(const std::vector<AudioDeviceType>& types,
                          const std::vector<MidiInputInfo>& midi) {
    pipe::Devices devices;
    for (const auto& type : types) {
        devices.audio.push_back({.type = type.name, .outputs = type.outputs});
    }
    for (const auto& input : midi) {
        devices.midi.push_back(input.name);
    }
    return devices;
}

/// See `ServiceHooks::listDevices`. Scans the audio devices again.
pipe::Devices listDevices(Live& live) {
    live.audioTypes = audioDeviceTypes(live.manager, live.log);
    return devicesList(live.audioTypes, availableMidiInputs());
}

/// The names in `inputs` that aren't in `others` (told apart by id), as a readable list.
std::string missingFrom(const std::vector<MidiInputInfo>& inputs,
                        const std::vector<MidiInputInfo>& others) {
    std::string list;
    for (const auto& input : inputs) {
        if (std::ranges::find(others, input) == others.end()) {
            list += (list.empty() ? "" : ", ") + input.name;
        }
    }
    return list;
}

/// MIDI inputs were plugged in or out (JUCE may say so a few times for one change): opens and
/// closes inputs to suit, and sends the new device list in a `devices` event, with the audio
/// devices as last scanned.
void midiDevicesChanged(Live& live) {
    auto available = availableMidiInputs();
    if (available == live.midiSeen) {
        return;
    }
    if (const auto added = missingFrom(available, live.midiSeen); !added.empty()) {
        logging::info(live.log, "MIDI input connected: {}", added);
    }
    if (const auto removed = missingFrom(live.midiSeen, available); !removed.empty()) {
        logging::info(live.log, "MIDI input disconnected: {}", removed);
    }
    live.midiSeen = std::move(available);
    live.midiRetryDelay = firstMidiRetrySeconds;
    syncMidiInputs(live, live.midiSeen);
    static_cast<void>(writeLine(pipe::eventLine(devicesList(live.audioTypes, live.midiSeen))));
}

/// See `ServiceHooks::status`.
pipe::Status status(Live& live) {
    pipe::Status status;
    if (auto* device = live.manager.getCurrentAudioDevice()) {
        status.audioType = utf8(device->getTypeName());
        status.audioOutput = utf8(device->getName());
        status.sampleRate = device->getCurrentSampleRate();
        status.bufferSize = device->getCurrentBufferSizeSamples();
    }
    for (const auto& input : live.rig->midi) {
        status.midiInputs.push_back(input.info.device.name);
    }
    status.recording = live.rig->recorder->recording();
    status.lateBlocks = live.rig->links->lateBlocks.load(std::memory_order_relaxed);
    if (auto* device = live.manager.getCurrentAudioDevice()) {
        if (const int xruns = device->getXRunCount(); xruns >= 0) {
            status.driverXruns = xruns;
        }
        status.load = live.rig->events.load;
    }
    return status;
}

/// See `ServiceHooks::startRecording`.
std::expected<std::filesystem::path, engine_core::Error> startRecording(Live& live) {
    auto* device = live.manager.getCurrentAudioDevice();
    if (device == nullptr) {
        return std::unexpected(
            engine_core::Error{"no audio output is open, so there's nothing to record"});
    }
    std::error_code error;
    std::filesystem::create_directories(live.recordingsFolder, error);
    if (error) {
        return std::unexpected(engine_core::Error{std::format(
            "can't create {}: {}", music_io::displayPath(live.recordingsFolder), error.message())});
    }
    auto path = recordingPath(live.recordingsFolder,
                              utf8(juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M-%S")));
    if (auto started = live.rig->recorder->start(path, device->getCurrentSampleRate()); !started) {
        return std::unexpected(std::move(started.error()));
    }
    logging::info(live.log, "recording to {}", music_io::displayPath(path));
    return path;
}

/// See `ServiceHooks::stopRecording`.
std::expected<RecordingSummary, engine_core::Error> stopRecording(Live& live) {
    auto summary = live.rig->recorder->stop();
    if (summary) {
        logging::info(live.log, "recording finished: {} ({:.1f} s)",
                      music_io::displayPath(summary->file), summary->seconds);
    }
    return summary;
}

/// Writes `lines` to stdout.
void writeLines(const std::vector<std::string>& lines) {
    for (const auto& line : lines) {
        static_cast<void>(writeLine(line));
    }
}

/// The main thread's loop: answers commands as soon as they arrive (woken by the stdin reader),
/// and about 30 times a second sends events, logs news from the audio side, and stops once asked
/// to or once stdin ends.
class MainLoop final : public juce::Timer, public juce::AsyncUpdater {
public:
    /// A loop serving `live` and `state` through `hooks`, with commands from `inbox`.
    MainLoop(Live& live, ServiceState& state, const ServiceHooks& hooks, Inbox& inbox,
             const std::atomic<bool>& stopRequested)
        : live(live), state(state), hooks(hooks), inbox(inbox), stopRequested(stopRequested) {}
    MainLoop(const MainLoop&) = delete;
    MainLoop& operator=(const MainLoop&) = delete;
    MainLoop(MainLoop&&) = delete;
    MainLoop& operator=(MainLoop&&) = delete;
    /// Stops the timer and drops any wake-up still pending.
    ~MainLoop() override {
        stopTimer();
        cancelPendingUpdate();
    }

    /// Woken by the stdin reader: answers what arrived.
    void handleAsyncUpdate() override { serve(); }

    /// About 30 times a second: see the class.
    void timerCallback() override {
        serve();
        if (auto solved = live.boardSolver.take()) {
            const auto event = modesEvent(*solved);
            logSolved(live, event);
            // The new board reaches the piano playing (step 6.4).
            live.board = solved->modes;
            if (live.rig) {
                changePiano(live, live.piano);
            }
            static_cast<void>(writeLine(pipe::eventLine(event)));
        }
        if (live.rig) {
            Rig& rig = *live.rig;
            flushKeyboard(rig);
            retryMidiInputs(live);
            reportNews(rig.monitor, *rig.links, live.log);
            const std::chrono::duration<double> now =
                std::chrono::steady_clock::now().time_since_epoch();
            for (const auto& event : liveEvents(rig.events, *rig.links, now.count())) {
                static_cast<void>(writeLine(pipe::eventLine(event)));
            }
        }
        if (stopRequested.load() || inputClosed(inbox)) {
            stopTimer();
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    }

private:
    /// Answers every line waiting.
    void serve() {
        for (const auto& line : takeLines(inbox)) {
            writeLines(handleLine(state, hooks, live.log, line));
        }
    }

    Live& live;
    ServiceState& state;
    const ServiceHooks& hooks;
    Inbox& inbox;
    const std::atomic<bool>& stopRequested;
};

} // namespace

void runService(const ServiceOptions& options, const ServiceLogs& logs,
                const std::atomic<bool>& stopRequested) {
    const logging::Log& log = logs.log;
    // This thread becomes JUCE's message thread: device notifications arrive through it.
    juce::MessageManager::getInstance();
    {
        Live live;
        live.log = log;
        live.problemLog = logs.problems;
        live.recordingsFolder = options.recordingsFolder;

        ServiceState state{.settings = {}, .started = false};
        const ServiceHooks hooks{
            .playNote = [&live](const engine_core::NoteEvent& event) { playNote(live, event); },
            .changePiano = [&live](const models::PianoConfig& piano) { changePiano(live, piano); },
            .restartDevices =
                [&live](const settings::Settings& settings) { restartDevices(live, settings); },
            .listDevices = [&live] { return listDevices(live); },
            .status = [&live] { return status(live); },
            .startRecording = [&live] { return startRecording(live); },
            .stopRecording = [&live] { return stopRecording(live); },
            .solveBoardNow =
                [&live](const settings::Settings& settings) {
                    return solveBoardNow(live, settings);
                },
            .solveBoard =
                [&live](const settings::Settings& settings) {
                    live.boardSolver.solve(settings.piano.soundboard, settings.piano.string);
                },
        };

        const auto inbox = std::make_shared<Inbox>();
        MainLoop loop(live, state, hooks, *inbox, stopRequested);
        setWake(*inbox, [&loop] { loop.triggerAsyncUpdate(); });
        startStdinReader(inbox);
        live.midiSeen = availableMidiInputs();
        live.audioTypes = audioDeviceTypes(live.manager, log); // nothing is playing yet
        live.midiWatch =
            juce::MidiDeviceListConnection::make([&live] { midiDevicesChanged(live); });
        static_cast<void>(writeLine(pipe::eventLine(
            pipe::Ready{.version = options.version, .maxLineBytes = pipe::maxLineBytes})));
        logging::info(log, "ready; waiting for settings.init to open the devices");
        loop.startTimer(eventIntervalMs);
        juce::MessageManager::getInstance()->runDispatchLoop();

        setWake(*inbox, {}); // the reader may outlive the loop; it mustn't wake it any more
        logging::info(log, "stopping");
        live.midiWatch.reset();
        closeRig(live);
    }
    juce::MessageManager::deleteInstance();
    logging::info(log, "stopped");
}

} // namespace pianolab::live
