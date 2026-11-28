// Fuzz target: MusicXML files, plain (.musicxml, .xml) and compressed (.mxl, a zip), as
// `piano-lab render` reads them (docs/security.md, T17). The first byte picks which reader.

#include "fuzz_support.hpp"

#include <pianolab/music_io/musicxml.hpp>

// NOLINTNEXTLINE(readability-identifier-naming): the name libFuzzer looks for
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace pianolab;
    if (size == 0) {
        return 0;
    }
    if ((data[0] & 1U) == 0) {
        fuzzing::checkReading(music_io::readMusicXml(fuzzing::text(data + 1, size - 1)));
    } else {
        fuzzing::checkReading(music_io::readCompressedMusicXml(fuzzing::bytes(data + 1, size - 1)));
    }
    return 0;
}
