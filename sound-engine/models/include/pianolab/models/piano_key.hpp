#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/board_sound.hpp>
#include <pianolab/models/hammer.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <cstddef>
#include <span>
#include <variant>
#include <vector>

/// The set of key models the engine can play, as one type the keyboard holds.
namespace pianolab::models {

/// Any key model. A new model is added here, and the compiler then checks every place that
/// handles keys knows about it.
using PianoKey = std::variant<StringKey>;

/// Strikes the model `key` holds with `velocity` (0-1) and returns the struck key.
[[nodiscard]] PianoKey strike(const PianoKey& key, float velocity) noexcept;

/// Releases the model `key` holds (the damper comes down) and returns the released key.
[[nodiscard]] PianoKey release(const PianoKey& key) noexcept;

/// Lifts the damper of the model `key` holds off its string, without striking it (the sustain
/// pedal goes down), and returns the key.
[[nodiscard]] PianoKey lift(const PianoKey& key) noexcept;

/// Adds the sound of the model `key` holds into `out` (its force on the board, and what's heard
/// of it directly) and returns the key's new state. Real-time safe: never allocates or throws.
[[nodiscard]] PianoKey renderAdd(const PianoKey& key, engine_core::KeySound out) noexcept;

/// True when the model `key` holds is quiet enough to skip rendering.
[[nodiscard]] bool isSilent(const PianoKey& key) noexcept;

/// True while the other keys can move the strings of the model `key` holds: its damper is off.
[[nodiscard]] bool undamped(const PianoKey& key) noexcept;

/// True when `drive`, what the other keys push on the model `key` holds, could make it heard.
[[nodiscard]] bool stirred(const PianoKey& key, std::span<const float> drive) noexcept;

/// Hands the board key number `index`, the model `key` holds, as a stretch starts, so it can
/// carry its strings' motion to the other keys' (see `engine_core::Carries`). Real-time safe.
void share(BoardSound& board, std::size_t index, const PianoKey& key) noexcept;

/// `live` with the settings of `fresh`, the same key built from new settings, keeping its sound
/// (see the model's own `adopt`). If `fresh` is another model, it replaces `live` outright.
[[nodiscard]] PianoKey adopt(const PianoKey& live, const PianoKey& fresh) noexcept;

/// The keyboard the audio service plays: the keys on their board, which you hear (step 6.5).
using PianoKeyboard = engine_core::Keyboard<PianoKey, BoardSound>;

/// The keys alone, heard as the force each puts on its bridge: what the strings' own tests listen
/// to.
using StringKeyboard = engine_core::Keyboard<PianoKey>;

/// The pressure at an ear, in pascals, that a sample of 1 is when `string.gain` is 1: the
/// loudest strike a single key gives an ear at the bench, played as hard as it goes (G♯4 on the
/// built-in grand, on one of the board's modes, about 7.6 Pa, 112 dB SPL as a peak; measured in
/// step 9.3, whose board is supple and damped as a real one is: the treble, which led before,
/// now radiates less. It was D6 at 15 Pa after step 7.6, and 6 Pa when the board was first
/// heard). So at any gain the loudest key played alone peaks at about the gain.
inline constexpr double fullScalePressure = 7.6;

/// The whole piano's configuration: everything needed to build a `PianoKeyboard`. The defaults
/// are the built-in settings; user settings are merged over them before validation (step 0.5).
struct PianoConfig {
    engine_core::RenderConfig render;
    engine_core::TuningConfig tuning;
    StringConfig string;
    HammerConfig hammer;
    SoundboardConfig soundboard;
    /// How velocity becomes the hammers' speed: the keyboard's, not the piano's sound, so the
    /// presets leave it alone.
    TouchConfig touch;
};

/// Validates the whole piano configuration. Always returns a usable one: every out-of-range
/// value is replaced with its built-in default and reported as an `Error` naming the setting,
/// e.g. "string.releaseT60: ...".
[[nodiscard]] engine_core::Validated<PianoConfig> validate(const PianoConfig& config);

/// A keyboard of stretch-tuned modal strings on the soundboard, built from a validated
/// configuration and the board's `modes`, solved from it (`solveBoardModes`; nothing for a board
/// that can't be solved, whose strings then end on its plain plate and its strips). Setup code:
/// call before audio starts. Can't fail, because the configuration is already valid.
[[nodiscard]] PianoKeyboard makePianoKeyboard(const engine_core::Valid<PianoConfig>& config,
                                              const BoardModes* modes);

/// The same keys, heard at their bridges (`StringKeyboard`): every partial's force on the bridge,
/// in newtons, in both channels, with nothing of the board but its give to the strings.
[[nodiscard]] StringKeyboard makeStringKeyboard(const engine_core::Valid<PianoConfig>& config,
                                                const BoardModes* modes);

/// How many of each key's partials `lossesTable` takes apart: as many as the comparison with the
/// reference pianos measures (docs/rendering.md).
inline constexpr int partialsTakenApart = 8;

/// One partial's losses on the built piano, in nepers per second (step 7.3).
struct PartialLosses {
    int number = 1;         ///< 1 the fundamental
    double frequency = 0.0; ///< Hz, as the struck unison sounds it on the board
    Losses ownString;       ///< what one of its strings loses alone (`lossesOf`)
    double struck = 0.0;    ///< the struck unison's decay, its strings moving together
};

/// One key's partials' losses.
struct KeyLosses {
    int note = 0;
    std::vector<PartialLosses> partials;
};

/// Every key's first `partialsTakenApart` partials' losses, its strings tuned and on the board as
/// `makePianoKeyboard` builds them: where each partial's energy goes, to set beside the decay
/// measured on the reference pianos. Setup code: solving the unisons takes a moment.
[[nodiscard]] std::vector<KeyLosses> lossesTable(const engine_core::Valid<PianoConfig>& config,
                                                 const BoardModes* modes);

} // namespace pianolab::models
