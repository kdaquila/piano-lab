// The real-time rule: rendering must never allocate memory.
//
// This test binary includes count_allocations.cpp, which replaces the global operator new/delete
// with versions that count allocations while a check is running. It's its own executable because
// the replacement applies to the whole program.

#include "harness.hpp"

#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/testing/count_allocations.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

using pianolab::testing::countAllocations;

// --- The checker works --------------------------------------------------------------------------

namespace {

// Somewhere to put results so the compiler can't optimise the allocations away.
void* volatile sink = nullptr;

struct alignas(64) CacheLineAligned {
    std::array<std::byte, 64> data;
};

} // namespace

TEST_CASE("the checker catches a deliberate allocation") {
    const auto count = countAllocations([] {
        std::vector<int> numbers(100);
        sink = numbers.data();
    });
    CHECK(count >= 1);
}

TEST_CASE("the checker catches an over-aligned allocation") {
    const auto count = countAllocations([] {
        const auto aligned = std::make_unique<CacheLineAligned>();
        sink = aligned.get();
    });
    CHECK(count == 1);
}

TEST_CASE("the checker ignores allocations outside a check") {
    const std::vector<int> numbers(100);
    sink = const_cast<int*>(numbers.data()); // NOLINT(cppcoreguidelines-pro-type-const-cast)
    CHECK(countAllocations([] {}) == 0);
}

// --- Rendering never allocates ----------------------------------------------------------------

TEST_CASE("rendering never allocates") {
    namespace ec = pianolab::engine_core;
    using pianolab::models::testing::blockSize;

    // Setup may allocate: build the keyboard, buffers and event lists first.
    // The whole piano, its board ringing, as the audio service plays it.
    auto keyboard = pianolab::models::testing::makeTestPiano();
    ec::StereoSamples block;
    block.resize(blockSize);
    ec::StereoSamples big;
    big.resize((blockSize * 3) + 7);
    const ec::Stereo out = block.span(0, blockSize);
    const ec::Stereo oversized = big.span(0, big.size());
    std::vector<ec::TimedEvent> strikes;
    std::vector<ec::TimedEvent> releases;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const auto offset = static_cast<std::size_t>(note - ec::lowestNote);
        strikes.push_back(ec::noteOn(offset, note, 0.8F));
        releases.push_back(ec::noteOff(offset * 2, note));
    }
    // Misuse the engine recovers from, so the recovery paths are checked too.
    const std::vector<ec::TimedEvent> messy{ec::noteOn(40, 60, 1.5F), ec::noteOn(10, 200, 1.0F),
                                            ec::noteOff(9999, 60)};
    const std::vector<ec::TimedEvent> oddBlock{ec::noteOn(5, 69, 1.0F)};
    const std::vector<ec::TimedEvent> none;
    // New settings while it rings: a new level, and the board stood up, both fading in.
    pianolab::models::PianoConfig louder = pianolab::models::testing::testConfig();
    louder.string.gain = 0.5;
    louder.soundboard.upright = 1;
    const auto fresh = pianolab::models::testing::makeTestPiano(louder);

    const auto count = countAllocations([&] {
        // Every key struck, held, then released: the busiest case today.
        ec::render(keyboard, out, strikes);
        for (int block = 0; block < 100; ++block) {
            ec::render(keyboard, out, none);
        }
        ec::adoptSettings(keyboard, fresh);
        for (int block = 0; block < 10; ++block) {
            ec::render(keyboard, out, none);
        }
        ec::render(keyboard, out, releases);
        for (int block = 0; block < 200; ++block) {
            ec::render(keyboard, out, none);
        }
        // Odd-sized and oversized blocks, as audio drivers sometimes deliver.
        ec::render(keyboard, out.subspan(0, 17), oddBlock);
        ec::render(keyboard, oversized, none);
        ec::render(keyboard, out, messy);
    });

    CHECK(count == 0);
    // The messy events and the oversized block were recovered from and recorded.
    CHECK(keyboard.diagnostics.total > 0);
}
