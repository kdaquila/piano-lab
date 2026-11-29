// Fuzz target: the service pipe (docs/security.md, T16 and T18). Input is split into lines and
// read as requests, as the audio service does with its stdin. Settings the audio service accepts
// (`settings.set` or `settings.init`) must be applied exactly as given. Each line is also read as
// the settings `piano-lab render` sends a render, which must never crash either.

#include "fuzz_support.hpp"

#include <pianolab/live/pipe_io.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/settings/settings.hpp>

#include <cstddef>
#include <utility>
#include <variant>

namespace {

/// Applies `values` to the built-in settings and checks that, if accepted, each setting now holds
/// exactly the value given.
void checkApplied(const pianolab::pipe::SettingValues& values) {
    using namespace pianolab;
    const auto changed = settings::withChanges(settings::Settings{}, values);
    if (!changed) {
        return;
    }
    const auto now = settings::valuesOf(*changed);
    for (const auto& [name, value] : values) {
        const auto found = now.find(name);
        fuzzing::check(found != now.end() && found->second == value,
                       "accepted settings hold the values given");
    }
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
        const auto renderSettings = pipe::readRenderSettings(line);
        fuzzing::check(renderSettings || !renderSettings.error().empty(), "a refusal says why");
        const auto request = pipe::readRequest(line);
        if (!request) {
            continue;
        }
        if (const auto* set = std::get_if<pipe::SetSettings>(&request->command)) {
            checkApplied(set->values);
        } else if (const auto* init = std::get_if<pipe::InitSettings>(&request->command)) {
            checkApplied(init->values);
        }
    }
    return 0;
}
