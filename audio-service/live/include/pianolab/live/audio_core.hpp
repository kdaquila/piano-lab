#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/limiter.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/live/live_midi.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/rt/spsc_queue.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

/// The audio core: what the audio thread does every block, and how other threads talk to it.
/// Free of JUCE and devices, so tests drive it block by block exactly as a sound card would.
namespace pianolab::live {

/// How many MIDI inputs can be open at once. Their queues are made up front, so inputs can come
/// and go (keyboards plugged in or out) while audio plays; one more queue is for the screen.
inline constexpr std::size_t maxMidiInputs = 16;
/// How many events each live input's queue holds: far more than a pianist can play between
/// two audio blocks.
inline constexpr std::size_t liveEventQueueCapacity = 1024;
/// The most events applied in one block; any more wait for the next block.
inline constexpr std::size_t maxEventsPerBlock = 1024;
/// How many diagnostics updates can wait for the monitor.
inline constexpr std::size_t diagnosticsQueueCapacity = 64;
/// Samples per recorded chunk.
inline constexpr std::size_t recordedChunkSamples = 512;
/// How many chunks can wait for the recorder: about 11 seconds at 48 kHz, so a slow disk
/// doesn't lose audio.
inline constexpr std::size_t recordingQueueChunks = 1024;

/// How many new keyboards (from setting changes) can wait for the audio thread. It takes them
/// every block, so a few cover a fast slider drag.
inline constexpr std::size_t keyboardQueueCapacity = 4;

/// How many played notes can wait for the main thread, which reports them for the touch's graph:
/// more than a pianist plays between two of its looks. Any more are left out.
inline constexpr std::size_t playedQueueCapacity = 256;

/// A note the piano played: its key and its velocity (0-1, a MIDI velocity over 127).
struct PlayedNote {
    int note = 0;
    float velocity = 0.0F;
};

/// The keys held down, one bit per key (bit `i` of word `i / 64` is key `i`, A0 = 0).
using HeldKeys = std::array<std::uint64_t, 2>;
static_assert(sizeof(HeldKeys) * 8 >= engine_core::keyCount);

/// A piece of the output on its way to the recorder.
struct RecordedChunk {
    std::uint32_t session = 0; ///< which recording it belongs to
    std::uint32_t count = 0;   ///< how many of each channel's samples are used
    std::array<float, recordedChunkSamples> left{};
    std::array<float, recordedChunkSamples> right{};
};

/// Everything the audio thread shares with other threads: one lock-free queue per pair of
/// threads, plus a few atomic numbers. Made once at startup (`makeAudioLinks`), before audio
/// starts, and never moved while the threads hold on to it.
struct AudioLinks {
    /// Live notes, one queue per input. Producer: that input's thread; consumer: audio.
    std::vector<std::unique_ptr<rt::SpscQueue<LiveEvent>>> inputs;
    /// The engine's diagnostics when they change. Producer: audio; consumer: the monitor.
    rt::SpscQueue<engine_core::Diagnostics> diagnostics{diagnosticsQueueCapacity};
    /// The output, while recording. Producer: audio; consumer: the recorder.
    rt::SpscQueue<RecordedChunk> recording{recordingQueueChunks};
    /// The recording the output belongs to, or 0 when not recording. Set by the recorder.
    std::atomic<std::uint32_t> recordingSession{0};
    /// Samples that didn't fit in the recording queue (the recorder fell behind).
    std::atomic<std::uint64_t> droppedRecordingSamples{0};
    /// Live events that didn't fit in their input's queue.
    std::atomic<std::uint64_t> droppedEvents{0};
    /// Sostenuto and soft pedal messages received, which the piano can't play yet.
    std::atomic<std::uint64_t> otherPedalMessages{0};
    /// Keyboards built from new settings, at the device's sample rate. Producer: the main
    /// thread; consumer: audio, which gives its keys the new settings (`adoptSettings`).
    rt::SpscQueue<models::PianoKeyboard> keyboards{keyboardQueueCapacity};
    /// Keyboards audio has taken the settings from, on their way back to be freed: a keyboard's
    /// keys are on the heap, and the audio thread never frees memory. Producer: audio; consumer:
    /// the main thread, which empties it before each push to `keyboards`. It holds one more than
    /// `keyboards`, so it always has room for everything the main thread has sent.
    rt::SpscQueue<models::PianoKeyboard> spentKeyboards{keyboardQueueCapacity + 1};
    /// The notes the piano played, with their velocities. Producer: audio; consumer: the main
    /// thread (`takePlayed`). Left out when full: they're only shown.
    rt::SpscQueue<PlayedNote> played{playedQueueCapacity};
    /// The keys held down (see `HeldKeys`), as of the last block. Written by audio when they
    /// change; read by the main thread. The two words are separate atomics, so a reader may
    /// briefly see one word newer than the other; the next read is right.
    std::array<std::atomic<std::uint64_t>, 2> heldKeys{};
    /// Whether the sustain pedal is down, as of the last block. Written by audio when it changes;
    /// read by the main thread.
    std::atomic<bool> sustain{false};
    /// The loudest output sample since the main thread last took it (`takePeak`), as an
    /// absolute value. Raised by audio every block.
    std::atomic<float> peak{0.0F};
    /// Blocks that took the audio thread longer to render than they last (`timeBlock`): each
    /// one is almost certainly an audible glitch. Raised by audio; read by anyone.
    std::atomic<std::uint64_t> lateBlocks{0};
    /// The highest load of any block since the main thread last took it (`takeLoad`): the time
    /// the block took to render over the time it lasts. Raised by audio every block.
    std::atomic<double> loadPeak{0.0};
    /// The time the audio thread spent rendering, and the time those blocks last, in nanoseconds,
    /// since the main thread last took them (`takeLoad`). Added to by audio every block.
    std::atomic<std::uint64_t> busyNanoseconds{0};
    std::atomic<std::uint64_t> blockNanoseconds{0};
};

/// On the audio thread, after a block of `samples` samples at `sampleRate` hertz that took
/// `seconds` to render: counts it in `AudioLinks::lateBlocks` when that's longer than the block
/// lasts, and adds it to the load (`takeLoad`). Never blocks or allocates.
void timeBlock(AudioLinks& links, std::size_t samples, double sampleRate, double seconds) noexcept;

/// How much of the audio blocks' time rendering took: 1 is all of it, and more is late.
struct Load {
    double peak = 0.0;    ///< the busiest block's share
    double average = 0.0; ///< the share over all the blocks
};

/// The load since the last call, resetting it. On the main thread. Both are 0 when no blocks ran.
[[nodiscard]] Load takeLoad(AudioLinks& links) noexcept;

/// The keys held down as the audio thread last published them (see `AudioLinks::heldKeys`).
[[nodiscard]] HeldKeys heldKeys(const AudioLinks& links) noexcept;

/// Whether the sustain pedal is down, as the audio thread last published it.
[[nodiscard]] bool sustainDown(const AudioLinks& links) noexcept;

/// The notes played since the last call, oldest first. On the main thread.
[[nodiscard]] std::vector<PlayedNote> takePlayed(AudioLinks& links);

/// The loudest output sample since the last call, resetting it to 0. On the main thread.
[[nodiscard]] float takePeak(AudioLinks& links) noexcept;

/// Links for `inputCount` live inputs. Setup code: allocates.
[[nodiscard]] std::unique_ptr<AudioLinks> makeAudioLinks(std::size_t inputCount);

/// On input `input`'s thread: reads one raw MIDI message and passes any note on to the audio
/// thread, stamped with `arrivedSeconds`, the sustain pedal too. The sostenuto and soft pedals
/// are counted; a full queue drops the event and counts it. Never blocks or allocates. Inputs past
/// the end of `links.inputs` are ignored.
void receiveMidi(AudioLinks& links, std::size_t input, std::span<const std::uint8_t> bytes,
                 double arrivedSeconds) noexcept;

/// Like `receiveMidi` above, also keeping `held` (the keys this input holds down) up to date on
/// the same thread, so they can be let go if the input goes away (`releaseKeys`).
void receiveMidi(AudioLinks& links, std::size_t input, HeldKeys& held,
                 std::span<const std::uint8_t> bytes, double arrivedSeconds) noexcept;

/// Lets go of every key in `held` and of the sustain pedal through input `input`, stamped
/// `arrivedSeconds`, and clears `held`: for an input that has gone (e.g. a keyboard unplugged
/// with keys or the pedal down). Call on the
/// input's producer thread, or once its producer has stopped. Never blocks or allocates.
void releaseKeys(AudioLinks& links, std::size_t input, HeldKeys& held,
                 double arrivedSeconds) noexcept;

/// On input `input`'s producer thread: passes `event` on to the audio thread, stamped with
/// `arrivedSeconds` (on the same clock as MIDI time stamps). A full queue drops it and counts it.
/// Never blocks or allocates. Inputs past the end of `links.inputs` are ignored.
void receiveNote(AudioLinks& links, std::size_t input, const engine_core::NoteEvent& event,
                 double arrivedSeconds) noexcept;

/// What only the audio thread touches: the keyboard, and scratch space allocated up front.
struct AudioState {
    models::PianoKeyboard keyboard;
    /// This block's events, by arrival. Sized to `maxEventsPerBlock` at setup and never resized,
    /// so filling it can't allocate.
    std::vector<LiveEvent> arrived;
    /// The events the engine plays, at the start of the block: the first `eventCount`. Sized
    /// like `arrived`.
    std::vector<engine_core::TimedEvent> blockEvents;
    std::size_t eventCount = 0;          ///< how many of `blockEvents` this block uses
    std::uint64_t publishedProblems = 0; ///< the diagnostics total last sent
    HeldKeys held{};                     ///< the keys held down on any input
    /// The keys each input holds down (MIDI inputs, then the screen): a key is let go only once
    /// no input holds it.
    std::array<HeldKeys, maxMidiInputs + 1> heldBy{};
    /// Whether the sustain pedal is down on any input, as the engine last heard.
    bool sustain = false;
    /// Whether each input holds the sustain pedal down: it comes up only once none does.
    std::array<bool, maxMidiInputs + 1> sustainBy{};
    /// The output's limiter, which keeps what the device gets inside full scale.
    engine_core::Limiter limiter{};
};

/// The audio thread's state for a piano built from `config` on its board's `modes` (see
/// `models::makePianoKeyboard`). Setup code: allocates.
[[nodiscard]] AudioState makeAudioState(const engine_core::Valid<models::PianoConfig>& config,
                                        const models::BoardModes* modes);

/// Renders one block of output, both channels, into `out` (overwriting it). The audio callback's
/// whole job:
///   1. gives the keys the settings of any new keyboard waiting (the newest last), so ringing
///      notes carry on with the new settings;
///   2. takes every note waiting in the input queues and applies them at the start of the block,
///      in the order they arrived (up to `maxEventsPerBlock`; any more wait for the next block),
///      publishing the keys held down and the sustain pedal when they change;
///   3. renders the piano, in pieces of at most the keyboard's `maxBlock`;
///   4. raises the published peak to the block's loudest sample;
///   5. while recording, copies the block to the recorder (counting what doesn't fit);
///   6. sends the engine's diagnostics to the monitor when they change.
/// Real-time safe: never allocates, locks, blocks or throws.
void processBlock(AudioState& state, AudioLinks& links, engine_core::Stereo out) noexcept;

} // namespace pianolab::live
