#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/models/hammer.hpp>

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace pianolab::models {

engine_core::Validated<HammerConfig> validate(const HammerConfig& config, std::string_view prefix) {
    std::vector<engine_core::Error> errors;
    HammerConfig checked = engine_core::checkFields(config, prefix, hammerConfigFields, errors);
    return {.config = engine_core::detail::makeValid(checked), .errors = std::move(errors)};
}

double strikePosition(const HammerConfig& config, int note) noexcept {
    return engine_core::curveAt(config.strikePosition, note);
}

Hammer hammerFor(const HammerConfig& config, int note) noexcept {
    constexpr double kilogramsPerGram = 0.001;
    return {.mass = engine_core::curveAt(config.mass, note) * kilogramsPerGram,
            .stiffness = engine_core::curveAt(config.feltStiffness, note),
            .exponent = engine_core::curveAt(config.feltExponent, note)};
}

double hammerSpeed(float velocity) noexcept {
    const double held = std::clamp(static_cast<double>(velocity), 0.0, 1.0);
    return slowestHammer + ((fastestHammer - slowestHammer) * held);
}

} // namespace pianolab::models
