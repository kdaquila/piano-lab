// What a voice costs (step 1.3): times the sound engine rendering ringing strings, for the
// benchmark in the quality gate (scripts/audio/benchmark.ts). Prints one JSON object on stdout.
//
// Each case renders one second of held, ringing strings at 48 kHz in 480-sample blocks (10 ms, a
// typical audio block), through the same `render` the audio service calls. Each is run many
// times and the fastest run kept: the fastest is the run the rest of the computer disturbed
// least, so it repeats best.
//
// Times on their own change with the computer, its power plan and how warm it is, so each case
// is also given relative to a fixed reference workload timed in the same run: a bare loop of the
// arithmetic one mode does each sample (turning a point on the unit circle). The gate compares
// those relative costs, which a faster or slower computer changes far less than the times.

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>
#include <pianolab/testing/cpu.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <numbers>
#include <print>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;

constexpr double sampleRate = 48'000.0;
constexpr std::size_t blockSize = 480;
/// How long each case renders, in samples: one second.
constexpr std::size_t renderSamples = 48'000;
/// How many times each case is run; the fastest counts.
constexpr int runs = 31;

/// Keeps the compiler from optimising away work whose result nothing else reads.
volatile double sink = 0.0;

/// Seconds since `start`.
double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/// The fastest of `runs` runs of a case and of its reference, in seconds.
struct Timing {
    double seconds = std::numeric_limits<double>::infinity();
    double reference = std::numeric_limits<double>::infinity();
};

/// Times `work` and `reference` `runs` times each, taking turns, so a stretch when the computer
/// is busier or slower falls on both alike; keeps the fastest of each.
template <typename W, typename R> Timing fastest(W work, R reference) {
    Timing best;
    for (int run = 0; run < runs; ++run) {
        best.reference = std::min(best.reference, reference());
        best.seconds = std::min(best.seconds, work());
    }
    return best;
}

/// The reference workload: `modes` points each turned on the unit circle once a sample for one
/// second, the arithmetic of the string's inner loop without anything around it. One point at a
/// time through the whole second, as the keyboard renders one key at a time: each step depends on
/// the last, so the compiler can't spread points across vector lanes, which would make the
/// reference's speed depend on the CPU's vector width while the strings' doesn't.
double timeReference(std::size_t modes, std::size_t samples = renderSamples) {
    const double step = 2.0 * std::numbers::pi * 440.0 / sampleRate;
    const double cosStep = std::cos(step);
    const double sinStep = std::sin(step);
    const auto start = std::chrono::steady_clock::now();
    double sum = 0.0;
    for (std::size_t m = 0; m < modes; ++m) {
        double cos = 1.0;
        double sin = 0.0;
        for (std::size_t sample = 0; sample < samples; ++sample) {
            sum += sin;
            const double turned = (cos * cosStep) - (sin * sinStep);
            sin = (sin * cosStep) + (cos * sinStep);
            cos = turned;
        }
    }
    const double took = secondsSince(start);
    sink = sink + sum;
    return took;
}

/// Renders `samples` (one second by default) of the keys from `lowest` to `highest` (MIDI notes)
/// struck at `velocity` (full by default) and held, from a fresh `keyboard`. Returns the time the
/// rendering took, in seconds.
double timeStrings(const models::PianoKeyboard& fresh, int lowest, int highest,
                   std::size_t samples = renderSamples, float velocity = 1.0F) {
    models::PianoKeyboard keyboard = fresh;
    std::vector<ec::TimedEvent> strikes;
    for (int note = lowest; note <= highest; ++note) {
        strikes.push_back(ec::noteOn(0, note, velocity));
    }
    std::vector<float> left(blockSize);
    std::vector<float> right(blockSize);
    const ec::Stereo block{.left = std::span(left), .right = std::span(right)};
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t done = 0; done < samples; done += blockSize) {
        const auto events = done == 0 ? std::span<const ec::TimedEvent>(strikes)
                                      : std::span<const ec::TimedEvent>{};
        ec::render(keyboard, block, events);
    }
    const double took = secondsSince(start);
    sink = sink + static_cast<double>(left.back()) + static_cast<double>(right.back());
    return took;
}

/// How many modes (partials) the keys from `lowest` to `highest` (MIDI notes) sound together.
std::size_t modesOf(const models::PianoKeyboard& keyboard, int lowest, int highest) {
    std::size_t modes = 0;
    for (int note = lowest; note <= highest; ++note) {
        const auto& key = keyboard.keys[static_cast<std::size_t>(note - ec::lowestNote)];
        modes += std::get<models::StringKey>(key).coeffs.modeCount;
    }
    return modes;
}

/// Prints one case as a JSON object member. A case that rendered `samples` rather than a second
/// gives its time scaled to one second of sound, its share of the CPU while it plays.
void printCase(std::string_view name, const Timing& timing, std::size_t modes, bool last,
               std::size_t samples = renderSamples) {
    const double perSecond =
        timing.seconds * static_cast<double>(renderSamples) / static_cast<double>(samples);
    std::println(R"(    "{}": {{ "seconds": {:.9f}, "relative": {:.4f}, "modes": {} }}{})", name,
                 perSecond, timing.seconds / timing.reference, modes, last ? "" : ",");
}

/// Runs every case and prints the results. Returns the exit code.
int run() {
    models::PianoConfig config;
    config.render.sampleRate = sampleRate;
    config.render.maxBlock = blockSize;
    config.render.vectorUnit = pianolab::testing::fastestVectorUnit();
    const auto validated = models::validate(config);
    if (!validated.errors.empty()) {
        std::println(stderr, "the benchmark's configuration is invalid: {}",
                     validated.errors.front().message);
        return 1;
    }
    const models::PianoKeyboard keyboard =
        models::makePianoKeyboard(validated.config, &pianolab::testing::builtInBoard());
    constexpr int a4 = 69;

    // Each case against a reference doing the same number of mode-samples: one per partial.
    const std::size_t oneModes = modesOf(keyboard, a4, a4);
    const std::size_t allModes = modesOf(keyboard, ec::lowestNote, ec::highestNote);
    const Timing oneString = fastest([&] { return timeStrings(keyboard, a4, a4); },
                                     [&] { return timeReference(oneModes); });
    const Timing allStrings =
        fastest([&] { return timeStrings(keyboard, ec::lowestNote, ec::highestNote); },
                [&] { return timeReference(allModes); });
    // The worst block: every hammer on its string at once, struck as softly as can be. Each key's
    // substeps are set by its fastest hammer, and the slowest stays on longest, so it costs most:
    // through the first 10 ms block most hammers are still on their strings.
    const Timing allStrikes = fastest(
        [&] {
            return timeStrings(keyboard, ec::lowestNote, ec::highestNote, blockSize, 1.0F / 127.0F);
        },
        [&] { return timeReference(allModes, blockSize); });

    std::println("{{");
    std::println(
        R"(  "sampleRate": {}, "blockSize": {}, "seconds": 1, "runs": {}, "vectorUnit": "{}",)",
        sampleRate, blockSize, runs,
        config.render.vectorUnit == ec::VectorUnit::Avx2 ? "avx2" : "plain");
    std::println(R"(  "cases": {{)");
    printCase("one string", oneString, oneModes, false);
    printCase("88 strings", allStrings, allModes, false);
    printCase("88 strikes", allStrikes, allModes, true, blockSize);
    std::println("  }}");
    std::println("}}");
    return 0;
}

} // namespace

int main() {
    try {
        return run();
    } catch (...) { // only when out of memory, or stdout is gone
        std::fputs("error: the benchmark couldn't run\n", stderr);
        return 1;
    }
}
