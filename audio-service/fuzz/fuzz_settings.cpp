// Fuzz target: the settings file (docs/security.md, T18). Whatever settings a file sets, writing
// them out and reading that back must give the same settings.

#include "fuzz_support.hpp"

#include <pianolab/settings/settings.hpp>

#include <string>

// NOLINTNEXTLINE(readability-identifier-naming): the name libFuzzer looks for
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace pianolab;
    const auto loaded = settings::parseSettings(fuzzing::text(data, size), "fuzz");
    if (!loaded) {
        return 0;
    }
    const std::string written = settings::settingsText(loaded->settings);
    const auto again = settings::parseSettings(written, "fuzz (written back)");
    fuzzing::check(again.has_value(), "settings written back can be read");
    fuzzing::check(settings::valuesOf(again->settings) == settings::valuesOf(loaded->settings),
                   "settings written back read as the same settings");
    return 0;
}
