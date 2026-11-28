// Fuzz target: the service pipe (docs/security.md, T16 and T18). Input is split into lines and
// read as requests, as the audio service does with its stdin. A `settings.set` the settings accept
// must survive being saved and read back, since its texts (device names) end up in the file.

#include "fuzz_support.hpp"

#include <pianolab/live/pipe_io.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <cstddef>
#include <string>
#include <utility>
#include <variant>

namespace {

/// Applies a `settings.set` to the built-in settings and checks the result saves and reads back.
void checkSaved(const pianolab::pipe::SetSettings& set) {
    using namespace pianolab;
    const auto changed = settings::withChanges(settings::Settings{}, set.values);
    if (!changed) {
        return;
    }
    const std::string written = settings::settingsText(*changed);
    const auto again = settings::parseSettings(written, "fuzz (saved)");
    fuzzing::check(again.has_value(), "saved settings can be read");
    fuzzing::check(settings::valuesOf(again->settings) == settings::valuesOf(*changed),
                   "saved settings read as the same settings");
}

} // namespace

// NOLINTNEXTLINE(readability-identifier-naming): the name libFuzzer looks for
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace pianolab;
    // Arrives in pieces, as from a pipe: cut where the input's own first byte says.
    const std::string_view input = fuzzing::text(data, size);
    const std::size_t cut = size == 0 ? 0 : static_cast<std::size_t>(data[0]) % (size + 1);
    live::LineSplitter splitter;
    auto lines = live::splitLines(splitter, input.substr(0, cut));
    for (auto& line : live::splitLines(splitter, input.substr(cut))) {
        lines.push_back(std::move(line));
    }
    for (const auto& line : lines) {
        fuzzing::check(line.size() <= pipe::maxLineBytes + 1, "lines are cut at the limit");
        const auto request = pipe::readRequest(line);
        if (!request) {
            continue;
        }
        if (const auto* set = std::get_if<pipe::SetSettings>(&request->command)) {
            checkSaved(*set);
        }
    }
    return 0;
}
