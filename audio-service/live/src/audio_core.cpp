#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/limiter.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/live/audio_core.hpp>
#include <pianolab/live/live_midi.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/rt/spsc_queue.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <variant>
#include <vector>

// The audio thread must never wait on a lock, so everything it shares through atomics must be
// lock-free.
static_assert(std::atomic<float>::is_always_lock_free && std::atomic<double>::is_always_lock_free &&
              std::atomic<std::uint64_t>::is_always_lock_free);

namespace pianolab::live {

namespace {

/// Sorts `events` by arrival time, keeping the order of events that arrived at the same time
/// (insertion sort: stable, allocation-free, and fast for the few events of one block, which
/// are mostly in order already).
void sortByArrival(std::span<LiveEvent> events) noexcept {
    for (std::size_t index = 1; index < events.size(); ++index) {
        const LiveEvent event = events[index];
        std::size_t hole = index;
        while (hole > 0 && events[hole - 1].arrivedSeconds > event.arrivedSeconds) {
            events[hole] = events[hole - 1];
            --hole;
        }
        events[hole] = event;
    }
}

/// Updates `held` for one event: a note-on holds its key down, a note-off lets it go. Notes off
/// the keyboard change nothing.
void updateHeld(HeldKeys& held, const engine_core::NoteEvent& event) noexcept {
    // get_if rather than std::visit, which may throw.
    const auto* on = std::get_if<engine_core::NoteOn>(&event);
    const auto* off = std::get_if<engine_core::NoteOff>(&event);
    const auto index = engine_core::keyIndex(on != nullptr    ? on->note
                                             : off != nullptr ? off->note
                                                              : 0);
    if (!index) {
        return;
    }
    const std::uint64_t bit = std::uint64_t{1} << (*index % 64);
    std::uint64_t& word = held.at(*index / 64);
    word = on != nullptr ? (word | bit) : (word & ~bit);
}

/// Whether key `index` is down in `held`.
bool isHeld(const HeldKeys& held, std::size_t index) noexcept {
    return (held.at(index / 64) >> (index % 64) & 1U) != 0;
}

/// Records a sustain pedal move from `input`, and returns whether the engine should play it: only
/// when it changes the pedal, which is down while any input holds it down. Moves from inputs past
/// `AudioState::sustainBy` always play, and set the pedal outright; the service never makes such
/// inputs (it has at most `maxMidiInputs` MIDI inputs and the screen), so they can't disagree
/// with the inputs it tracks.
bool holdPedal(AudioState& state, std::size_t input, bool down) noexcept {
    if (input >= state.sustainBy.size()) {
        state.sustain = down;
        return true;
    }
    state.sustainBy.at(input) = down;
    const bool anyDown = std::ranges::any_of(state.sustainBy, [](bool held) { return held; });
    if (anyDown == state.sustain) {
        return false;
    }
    state.sustain = anyDown;
    return true;
}

/// Records `event` in the keys held down, by its input and in all, and returns whether the engine
/// should play it. A note-off is dropped while another input still holds its key, so a key held on
/// two inputs sounds until both let go; the sustain pedal likewise (see `holdPedal`). Notes off
/// the keyboard, and events from inputs past `AudioState::heldBy`, always play.
bool holdKeys(AudioState& state, const LiveEvent& event) noexcept {
    if (const auto* pedal = std::get_if<engine_core::SustainPedal>(&event.event)) {
        return holdPedal(state, event.input, pedal->down);
    }
    const bool tracked = event.input < state.heldBy.size();
    if (tracked) {
        updateHeld(state.heldBy.at(event.input), event.event);
    }
    // get_if rather than std::visit, which may throw.
    if (const auto* off = std::get_if<engine_core::NoteOff>(&event.event); tracked && off) {
        const auto index = engine_core::keyIndex(off->note);
        if (index && std::ranges::any_of(state.heldBy, [&](const HeldKeys& held) {
                return isHeld(held, *index);
            })) {
            return false;
        }
    }
    updateHeld(state.held, event.event);
    return true;
}

/// Takes waiting events from every input queue into `state.arrived`, in arrival order, and
/// turns those the engine should play (see `holdKeys`) into engine events at the start of the
/// block in `state.blockEvents`.
void collectEvents(AudioState& state, AudioLinks& links) noexcept {
    const std::size_t room = std::min(state.arrived.size(), state.blockEvents.size());
    std::size_t count = 0;
    for (std::size_t input = 0; input < links.inputs.size(); ++input) {
        while (count < room) {
            auto event = links.inputs[input]->tryPop();
            if (!event) {
                break;
            }
            event->input = input;
            state.arrived[count++] = *event;
        }
    }
    const auto arrived = std::span(state.arrived).first(count);
    sortByArrival(arrived);
    const HeldKeys before = state.held;
    const bool sustainBefore = state.sustain;
    std::size_t played = 0;
    for (const auto& event : arrived) {
        if (holdKeys(state, event)) {
            state.blockEvents[played++] = {.at = 0, .event = event.event};
            // Only the piano's keys: the engine ignores notes off the keyboard.
            if (const auto* on = std::get_if<engine_core::NoteOn>(&event.event);
                on && engine_core::keyIndex(on->note)) {
                static_cast<void>(
                    links.played.tryPush(PlayedNote{.note = on->note, .velocity = on->velocity}));
            }
        }
    }
    state.eventCount = played;
    if (state.held != before) {
        for (std::size_t word = 0; word < state.held.size(); ++word) {
            links.heldKeys.at(word).store(state.held.at(word), std::memory_order_relaxed);
        }
    }
    if (state.sustain != sustainBefore) {
        links.sustain.store(state.sustain, std::memory_order_relaxed);
    }
}

/// Raises `links.peak` to the loudest sample in either channel of `out`, unless it's already
/// higher.
void raisePeak(AudioLinks& links, engine_core::Stereo out) noexcept {
    float loudest = 0.0F;
    for (const auto channel : {out.left, out.right}) {
        for (const float sample : channel) {
            loudest = std::max(loudest, std::abs(sample));
        }
    }
    float current = links.peak.load(std::memory_order_relaxed);
    while (loudest > current &&
           !links.peak.compare_exchange_weak(current, loudest, std::memory_order_relaxed)) {
    }
}

/// Copies `out` to the recorder in chunks, tagged with `session`. Counts what doesn't fit.
void sendToRecorder(AudioLinks& links, std::uint32_t session, engine_core::Stereo out) noexcept {
    RecordedChunk chunk;
    chunk.session = session;
    for (std::size_t start = 0; start < out.size(); start += recordedChunkSamples) {
        const auto part = out.subspan(start, std::min(recordedChunkSamples, out.size() - start));
        std::ranges::copy(part.left, chunk.left.begin());
        std::ranges::copy(part.right, chunk.right.begin());
        chunk.count = static_cast<std::uint32_t>(part.size());
        if (!links.recording.tryPush(chunk)) {
            links.droppedRecordingSamples.fetch_add(part.size(), std::memory_order_relaxed);
        }
    }
}

} // namespace

std::unique_ptr<AudioLinks> makeAudioLinks(std::size_t inputCount) {
    auto links = std::make_unique<AudioLinks>();
    for (std::size_t input = 0; input < inputCount; ++input) {
        links->inputs.push_back(std::make_unique<rt::SpscQueue<LiveEvent>>(liveEventQueueCapacity));
    }
    return links;
}

void receiveNote(AudioLinks& links, std::size_t input, const engine_core::NoteEvent& event,
                 double arrivedSeconds) noexcept {
    if (input >= links.inputs.size()) {
        return;
    }
    if (!links.inputs[input]->tryPush(
            LiveEvent{.event = event, .arrivedSeconds = arrivedSeconds})) {
        links.droppedEvents.fetch_add(1, std::memory_order_relaxed);
    }
}

void receiveMidi(AudioLinks& links, std::size_t input, std::span<const std::uint8_t> bytes,
                 double arrivedSeconds) noexcept {
    HeldKeys unused{};
    receiveMidi(links, input, unused, bytes, arrivedSeconds);
}

void receiveMidi(AudioLinks& links, std::size_t input, HeldKeys& held,
                 std::span<const std::uint8_t> bytes, double arrivedSeconds) noexcept {
    if (input >= links.inputs.size()) {
        return;
    }
    const MidiMeaning meaning = readMidiMessage(bytes);
    if (const auto* event = std::get_if<engine_core::NoteEvent>(&meaning)) {
        updateHeld(held, *event);
        receiveNote(links, input, *event, arrivedSeconds);
    } else if (std::holds_alternative<UnsupportedPedal>(meaning)) {
        links.otherPedalMessages.fetch_add(1, std::memory_order_relaxed);
    }
}

void releaseKeys(AudioLinks& links, std::size_t input, HeldKeys& held,
                 double arrivedSeconds) noexcept {
    for (std::size_t key = 0; key < engine_core::keyCount; ++key) {
        if (isHeld(held, key)) {
            receiveNote(
                links, input,
                engine_core::NoteOff{.note = engine_core::lowestNote + static_cast<int>(key)},
                arrivedSeconds);
        }
    }
    receiveNote(links, input, engine_core::SustainPedal{.down = false}, arrivedSeconds);
    held = {};
}

AudioState makeAudioState(const engine_core::Valid<models::PianoConfig>& config,
                          const models::BoardModes* modes) {
    return AudioState{.keyboard = models::makePianoKeyboard(config, modes),
                      .arrived = std::vector<LiveEvent>(maxEventsPerBlock),
                      .blockEvents = std::vector<engine_core::TimedEvent>(maxEventsPerBlock),
                      .eventCount = 0,
                      .publishedProblems = 0,
                      .held = {},
                      .heldBy = {},
                      .sustain = false,
                      .sustainBy = {},
                      .limiter = engine_core::makeLimiter(config->render.sampleRate)};
}

bool sustainDown(const AudioLinks& links) noexcept {
    return links.sustain.load(std::memory_order_relaxed);
}

std::vector<PlayedNote> takePlayed(AudioLinks& links) {
    std::vector<PlayedNote> notes;
    while (const auto note = links.played.tryPop()) {
        notes.push_back(*note);
    }
    return notes;
}

HeldKeys heldKeys(const AudioLinks& links) noexcept {
    return {links.heldKeys[0].load(std::memory_order_relaxed),
            links.heldKeys[1].load(std::memory_order_relaxed)};
}

void timeBlock(AudioLinks& links, std::size_t samples, double sampleRate, double seconds) noexcept {
    if (sampleRate <= 0.0 || samples == 0) {
        return; // no sample rate yet, or an empty block: nothing to compare with
    }
    const double lasts = static_cast<double>(samples) / sampleRate;
    if (seconds > lasts) {
        links.lateBlocks.fetch_add(1, std::memory_order_relaxed);
    }
    const double load = seconds / lasts;
    double current = links.loadPeak.load(std::memory_order_relaxed);
    while (load > current &&
           !links.loadPeak.compare_exchange_weak(current, load, std::memory_order_relaxed)) {
    }
    constexpr double nanoseconds = 1e9;
    links.busyNanoseconds.fetch_add(
        static_cast<std::uint64_t>(std::max(seconds, 0.0) * nanoseconds),
        std::memory_order_relaxed);
    links.blockNanoseconds.fetch_add(static_cast<std::uint64_t>(lasts * nanoseconds),
                                     std::memory_order_relaxed);
}

Load takeLoad(AudioLinks& links) noexcept {
    // Three separate atomics, so a block may land between the reads: its time then counts
    // towards the next call instead, which evens out.
    const double peak = links.loadPeak.exchange(0.0, std::memory_order_relaxed);
    const auto busy = links.busyNanoseconds.exchange(0, std::memory_order_relaxed);
    const auto lasted = links.blockNanoseconds.exchange(0, std::memory_order_relaxed);
    const double average =
        lasted == 0 ? 0.0 : static_cast<double>(busy) / static_cast<double>(lasted);
    return {.peak = peak, .average = average};
}

float takePeak(AudioLinks& links) noexcept {
    return links.peak.exchange(0.0F, std::memory_order_relaxed);
}

void processBlock(AudioState& state, AudioLinks& links, engine_core::Stereo out) noexcept {
    while (auto keyboard = links.keyboards.tryPop()) {
        engine_core::adoptSettings(state.keyboard, *keyboard);
        // Sent back to be freed: moving it hands its keys over, so nothing is freed here. The
        // queue has room for every keyboard the main thread can have sent (see
        // `AudioLinks::spentKeyboards`); if it ever hasn't, it's freed here, and that's recorded.
        if (!links.spentKeyboards.tryPush(std::move(*keyboard))) {
            engine_core::record(state.keyboard.diagnostics,
                                "a spent keyboard was freed on the audio thread");
        }
    }
    collectEvents(state, links);

    // Render in pieces no longer than the keyboard's maxBlock; the events go in the first.
    const std::size_t piece = std::max<std::size_t>(state.keyboard.maxBlock, 1);
    std::span<const engine_core::TimedEvent> events =
        std::span(state.blockEvents).first(state.eventCount);
    for (std::size_t start = 0; start < out.size(); start += piece) {
        engine_core::render(state.keyboard, out.subspan(start, std::min(piece, out.size() - start)),
                            events);
        events = {};
    }
    if (out.size() == 0 && !events.empty()) {
        engine_core::render(state.keyboard, out, events); // a zero-length block still plays notes
    }

    // What the device gets, heard and recorded: kept inside full scale.
    engine_core::limit(state.limiter, out);
    raisePeak(links, out);

    if (const auto session = links.recordingSession.load(std::memory_order_acquire); session != 0) {
        sendToRecorder(links, session, out);
    }

    const auto& diagnostics = state.keyboard.diagnostics;
    if (diagnostics.total != state.publishedProblems && links.diagnostics.tryPush(diagnostics)) {
        state.publishedProblems = diagnostics.total;
    }
}

} // namespace pianolab::live
