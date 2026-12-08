#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/board_sound.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/hearing.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <array>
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
static_assert(engine_core::Body<BoardSound>);
static_assert(engine_core::Carries<BoardSound, PianoKey>);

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

PianoKey renderAdd(const PianoKey& key, engine_core::KeySound out) noexcept {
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

bool undamped(const PianoKey& key) noexcept {
    return dispatch<bool>(key, [](const auto& model) { return undamped(model); }, false);
}

bool stirred(const PianoKey& key, std::span<const float> drive) noexcept {
    return dispatch<bool>(key, [drive](const auto& model) { return stirred(model, drive); }, false);
}

void share(BoardSound& board, std::size_t index, const PianoKey& key) noexcept {
    if (const auto* string = std::get_if<StringKey>(&key)) {
        share(board.sympathy, index, *string);
    }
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

namespace {

/// Every key's strings, on `bridges`, heard as `hearing` says for each key (by default every
/// partial pushing on the board). The tuner tunes each as it sounds on its bridge.
template <typename Hear>
engine_core::Keyboard<PianoKey, typename Hear::Body>
stringsOn(const engine_core::Valid<PianoConfig>& config, const KeyBridges& bridges,
          typename Hear::Body body, const Hear& hear) {
    const auto render = engine_core::validPart(config, &PianoConfig::render);
    const auto string = engine_core::validPart(config, &PianoConfig::string);
    const auto hammer = engine_core::validPart(config, &PianoConfig::hammer);
    const auto touch = engine_core::validPart(config, &PianoConfig::touch);
    const double sampleRate = render->sampleRate;
    const auto pitches = stretchTuning(config->tuning, config->string, bridges);
    return engine_core::makeKeyboard<PianoKey>(render, std::move(body), [&](int note) -> PianoKey {
        const auto index = static_cast<std::size_t>(note - engine_core::lowestNote);
        const double pitch = pitches.at(index);
        const KeyBridge& bridge = bridges.at(index);
        const double tuned = tunedOnBoard(*string, note, pitch, bridge);
        StringKey key =
            makeStringKey(note, tuned, string, hammer, touch, sampleRate, bridge, hear(index));
        key.coeffs.vectorUnit = render->vectorUnit;
        return key;
    });
}

/// Every partial pushing on the board, heard at the bridge.
struct AtTheBridge {
    using Body = engine_core::AtTheBridge;
    KeyHearing operator()(std::size_t /*key*/) const { return {}; }
};

/// What each key hears directly.
struct Directly {
    using Body = BoardSound;
    const std::vector<KeyHearing>* keys = nullptr;
    KeyHearing operator()(std::size_t key) const { return keys->at(key); }
};

} // namespace

StringKeyboard makeStringKeyboard(const engine_core::Valid<PianoConfig>& config,
                                  const BoardModes* modes) {
    const KeyBridges bridges = keyBridges(config->soundboard, config->string, modes);
    return stringsOn(config, bridges, engine_core::AtTheBridge{}, AtTheBridge{});
}

PianoKeyboard makePianoKeyboard(const engine_core::Valid<PianoConfig>& config,
                                const BoardModes* modes) {
    const KeyBridges bridges = keyBridges(config->soundboard, config->string, modes);
    // The board the strings lie on: the one solved, if it is (see `keyBridges`). Its pose is the
    // settings' own, which doesn't change its modes.
    SoundboardConfig board = modes != nullptr ? modes->board : config->soundboard;
    board.upright = config->soundboard.upright;
    const SoundboardLayout layout = layOutSoundboard(board, config->string);
    const Listener listener = listenerFor(board, layout);
    // The lid is the settings' own, as the pose is: it doesn't change the board's modes.
    board.lid = config->soundboard.lid;
    const Lid lid = lidFor(board, layout);
    const BoardSize size = boardSize(board, layout, modes);
    const double level = config->string.gain / fullScalePressure;
    std::vector<KeyHearing> hearing;
    hearing.reserve(engine_core::keyCount);
    for (std::size_t key = 0; key < engine_core::keyCount; ++key) {
        const KeyBridge& bridge = bridges.at(key);
        hearing.push_back(keyHearing(listener, lid, layout.keys.at(key).bridge, bridge, bridge.upTo,
                                     size.mass, size.area, level));
    }
    BoardSound sound =
        makeBoardSound(modes, bridges, listener, lid, config->soundboard.rimDepth, level,
                       config->string.silenceThreshold, config->render.sampleRate);
    sound.vectorUnit = config->render.vectorUnit;
    PianoKeyboard keyboard =
        stringsOn(config, bridges, std::move(sound), Directly{.keys = &hearing});
    // The keys' strings, pushing one another through the board (step 6.6).
    std::array<const StringKey*, engine_core::keyCount> strings{};
    for (std::size_t key = 0; key < engine_core::keyCount; ++key) {
        strings.at(key) = std::get_if<StringKey>(&keyboard.keys[key]);
    }
    keyboard.body.sympathy = makeSympathy(strings, bridges, config->render.sampleRate);
    return keyboard;
}

std::vector<KeyLosses> lossesTable(const engine_core::Valid<PianoConfig>& config,
                                   const BoardModes* modes) {
    const KeyBridges bridges = keyBridges(config->soundboard, config->string, modes);
    const auto pitches = stretchTuning(config->tuning, config->string, bridges);
    std::vector<KeyLosses> table;
    table.reserve(engine_core::keyCount);
    for (std::size_t key = 0; key < engine_core::keyCount; ++key) {
        const int note = engine_core::lowestNote + static_cast<int>(key);
        const KeyBridge& bridge = bridges.at(key);
        const double tuned = tunedOnBoard(config->string, note, pitches.at(key), bridge);
        KeyLosses losses{.note = note, .partials = {}};
        losses.partials.reserve(partialsTakenApart);
        for (int number = 1; number <= partialsTakenApart; ++number) {
            const Unison struck = unison(config->string, note, tuned, number, bridge);
            losses.partials.push_back(
                {.number = number,
                 .frequency = struck.sharedFrequency,
                 .ownString = lossesOf(config->string, note, tuned, number, bridge),
                 .struck = struck.sharedDecayRate});
        }
        table.push_back(std::move(losses));
    }
    return table;
}

} // namespace pianolab::models
