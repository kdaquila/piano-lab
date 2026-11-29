#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/settings/settings.hpp>

#include <utility>
#include <vector>

namespace pianolab::settings {

engine_core::Validated<AudioSettings> validate(const AudioSettings& settings) {
    std::vector<engine_core::Error> errors;
    AudioSettings checked = engine_core::checkFields(settings, "audio.", audioNumberFields, errors);
    return {.config = engine_core::detail::makeValid(std::move(checked)),
            .errors = std::move(errors)};
}

} // namespace pianolab::settings
