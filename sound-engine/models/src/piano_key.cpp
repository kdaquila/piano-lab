#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <cstddef>
#include <iterator>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pianolab::models {

static_assert(engine_core::KeyModel<StringKey>);
static_assert(engine_core::KeyModel<PianoKey>);
static_assert(engine_core::AdoptsSettings<StringKey>);
static_assert(engine_core::AdoptsSettings<PianoKey>);

namespace {

/// Calls `visitor` with the model a key holds and returns its result.
///
/// Like std::visit, but it can never throw: std::visit throws if a variant is empty, which can
/// only happen when assigning a model throws, and ours never do. If it ever were empty, this
/// returns `fallback` instead, so the audio thread keeps going.
template <typename R, typename F, typename... Ts>
R dispatch(const std::variant<Ts...>& key, const F& visitor, R fallback) noexcept {
    R result = fallback;
    // Tries each model type in turn; exactly one matches.
    (void)((std::get_if<Ts>(&key) != nullptr && (result = visitor(*std::get_if<Ts>(&key)), true)) ||
           ...);
    return result;
}

} // namespace

PianoKey strike(const PianoKey& key, float velocity) noexcept {
    return dispatch<PianoKey>(
        key, [velocity](const auto& model) { return PianoKey{strike(model, velocity)}; }, key);
}

PianoKey release(const PianoKey& key) noexcept {
    return dispatch<PianoKey>(key, [](const auto& model) { return PianoKey{release(model)}; }, key);
}

PianoKey lift(const PianoKey& key) noexcept {
    return dispatch<PianoKey>(key, [](const auto& model) { return PianoKey{lift(model)}; }, key);
}

PianoKey renderAdd(const PianoKey& key, std::span<float> out) noexcept {
    return dispatch<PianoKey>(
        key, [out](const auto& model) { return PianoKey{renderAdd(model, out)}; }, key);
}

PianoKey adopt(const PianoKey& live, const PianoKey& fresh) noexcept {
    return dispatch<PianoKey>(
        fresh,
        [&live](const auto& model) {
            using M = std::remove_cvref_t<decltype(model)>;
            const auto* same = std::get_if<M>(&live);
            return same != nullptr ? PianoKey{adopt(*same, model)} : PianoKey{model};
        },
        fresh);
}

bool isSilent(const PianoKey& key) noexcept {
    return dispatch<bool>(key, [](const auto& model) { return isSilent(model); }, true);
}

engine_core::Validated<PianoConfig> validate(const PianoConfig& config) {
    auto render = engine_core::validate(config.render, "render.");
    auto tuning = engine_core::validate(config.tuning, "tuning.");
    auto string = validate(config.string, "string.");
    auto hammer = validate(config.hammer, "hammer.");
    auto touch = validate(config.touch, "touch.");
    auto soundboard = validate(config.soundboard, "soundboard.");

    std::vector<engine_core::Error> errors;
    for (auto* part : {&render.errors, &tuning.errors, &string.errors, &hammer.errors,
                       &touch.errors, &soundboard.errors}) {
        errors.insert(errors.end(), std::make_move_iterator(part->begin()),
                      std::make_move_iterator(part->end()));
    }
    const PianoConfig checked{.render = *render.config,
                              .tuning = *tuning.config,
                              .string = *string.config,
                              .hammer = *hammer.config,
                              .soundboard = *soundboard.config,
                              .touch = *touch.config};
    return {.config = engine_core::detail::makeValid(checked), .errors = std::move(errors)};
}

PianoKeyboard makePianoKeyboard(const engine_core::Valid<PianoConfig>& config,
                                const BoardModes* modes) {
    const auto render = engine_core::validPart(config, &PianoConfig::render);
    const auto string = engine_core::validPart(config, &PianoConfig::string);
    const auto hammer = engine_core::validPart(config, &PianoConfig::hammer);
    const auto touch = engine_core::validPart(config, &PianoConfig::touch);
    const double sampleRate = render->sampleRate;
    const KeyBridges bridges = keyBridges(config->soundboard, config->string, modes);
    const auto pitches = stretchTuning(config->tuning, config->string, bridges);
    return engine_core::makeKeyboard<PianoKey>(render, [&](int note) -> PianoKey {
        const double pitch = pitches.at(static_cast<std::size_t>(note - engine_core::lowestNote));
        const KeyBridge& bridge =
            bridges.at(static_cast<std::size_t>(note - engine_core::lowestNote));
        const double tuned = tunedOnBoard(*string, note, pitch, bridge);
        StringKey key = makeStringKey(note, tuned, string, hammer, touch, sampleRate, bridge);
        key.coeffs.vectorUnit = render->vectorUnit;
        return key;
    });
}

} // namespace pianolab::models
