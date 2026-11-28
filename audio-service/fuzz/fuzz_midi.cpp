// Fuzz target: MIDI files, as `piano-lab render` reads them (docs/security.md, T17).

#include "fuzz_support.hpp"

#include <pianolab/music_io/midi.hpp>

// NOLINTNEXTLINE(readability-identifier-naming): the name libFuzzer looks for
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace pianolab;
    fuzzing::checkReading(music_io::readMidi(fuzzing::bytes(data, size)));
    return 0;
}
