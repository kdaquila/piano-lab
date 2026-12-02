#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/models/hammer.hpp>

#include <cmath>
#include <numbers>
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

double contactTime(const HammerConfig& config, int note) noexcept {
    constexpr double kilogramsPerGram = 0.001;
    const double mass = engine_core::curveAt(config.mass, note) * kilogramsPerGram;
    const double stiffness = engine_core::curveAt(config.stiffness, note);
    return std::numbers::pi * std::sqrt(mass / stiffness);
}

double partialStrength(double position, double contact, int number, double frequency) noexcept {
    // The strike position: partial n's shape at the hammer is sin(n pi b).
    const double shape = std::sin(number * std::numbers::pi * position);
    // The felt's contact: the half-sine pulse's spectral envelope, flat below 1 / (2 contact)
    // and falling 12 dB an octave above it.
    const double ratio = 2.0 * frequency * contact;
    return shape / (1.0 + (ratio * ratio));
}

} // namespace pianolab::models
