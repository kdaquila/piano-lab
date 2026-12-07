#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/models/hammer.hpp>

#include <algorithm>
#include <cmath>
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
            .exponent = engine_core::curveAt(config.feltExponent, note),
            .loss = engine_core::curveAt(config.feltLoss, note)};
}

engine_core::Validated<TouchConfig> validate(const TouchConfig& config, std::string_view prefix) {
    std::vector<engine_core::Error> errors;
    TouchConfig checked = engine_core::checkFields(config, prefix, touchConfigFields, errors);
    return {.config = engine_core::detail::makeValid(checked), .errors = std::move(errors)};
}

double hammerSpeed(const TouchConfig& touch, float velocity) noexcept {
    constexpr double lowest = 1.0;
    constexpr double highest = 127.0;
    const double midi = static_cast<double>(velocity) * highest;
    const double x = std::clamp((midi - lowest) / (highest - lowest), 0.0, 1.0);
    const double bend = std::pow(4.0, touch.weight);
    return touch.slowestHammer *
           std::pow(touch.fastestHammer / touch.slowestHammer, std::pow(x, bend));
}

double topSpeed(const TouchConfig& touch) noexcept {
    return std::max(touch.slowestHammer, touch.fastestHammer);
}

} // namespace pianolab::models
