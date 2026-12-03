#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/models/piano_key.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

/// The audio service's settings: the piano's and the devices'.
///
/// Every setting is declared once, in a field table: the engine's tables for the piano, and the
/// tables below for the devices. The same tables describe the settings (`piano-lab-audio schema`,
/// which the web server's settings layer reads to check and write settings.toml) and read and
/// change them by name. The audio service never reads the file: it is given its values.
namespace pianolab::settings {

/// One text setting of the settings struct `C`.
template <typename C> struct TextField {
    std::string_view name;        ///< the setting's name, e.g. "output"
    std::string C::* member;      ///< the struct member it describes
    std::string_view description; ///< one line for the settings file and the UI
};

/// One setting of the settings struct `C` holding a list of names.
template <typename C> struct TextListField {
    std::string_view name;                ///< the setting's name, e.g. "inputs"
    std::vector<std::string> C::* member; ///< the struct member it describes
    std::string_view description;         ///< one line for the settings file and the UI
};

/// Which audio output the server plays through. Names are the ones the operating system shows; an
/// empty name means the default.
struct AudioSettings {
    /// The kind of audio device, e.g. "Windows Audio", "Windows Audio (Exclusive Mode)" or "ASIO".
    /// Empty: the first kind that has an output.
    std::string type;
    /// The output device of that type. Empty: the type's default output.
    std::string output;
    /// The sample rate to ask the device for, in hertz. A device that can't do it uses its
    /// closest one.
    double sampleRate = 48'000.0;
    /// The buffer size to ask the device for, in samples. 0: the device's own. A device that can't
    /// do it uses its closest one.
    std::size_t bufferSize = 0;
};

/// The `[audio]` text settings, declared once.
inline constexpr std::tuple audioTextFields{
    TextField<AudioSettings>{
        .name = "type",
        .member = &AudioSettings::type,
        .description = "Kind of audio device, e.g. \"Windows Audio\" or \"ASIO\"; empty for the "
                       "first kind with an output",
    },
    TextField<AudioSettings>{
        .name = "output",
        .member = &AudioSettings::output,
        .description = "Output device, as the system names it; empty for the default",
    },
};

/// The `[audio]` number settings, declared once.
inline constexpr std::tuple audioNumberFields{
    engine_core::Field<AudioSettings, double>{
        .name = "sampleRate",
        .member = &AudioSettings::sampleRate,
        .min = 8'000.0,
        .max = 384'000.0,
        .unit = "Hz",
        .description = "Sample rate to ask the device for; it uses its closest if it can't",
    },
    engine_core::Field<AudioSettings, std::size_t>{
        .name = "bufferSize",
        .member = &AudioSettings::bufferSize,
        .min = 0,
        .max = 8'192,
        .unit = "samples",
        .description = "Buffer size to ask the device for; 0 for the device's own",
    },
};

/// Validates the audio settings. Always returns usable ones: out-of-range numbers are replaced
/// with the built-in values, each reported as an `Error` naming the setting ("audio.…").
[[nodiscard]] engine_core::Validated<AudioSettings> validate(const AudioSettings& settings);

/// Which MIDI inputs the server listens to.
struct MidiSettings {
    /// The inputs to open, by the names the system shows. Empty: every input.
    std::vector<std::string> inputs;
};

/// The `[midi]` settings, declared once.
inline constexpr std::tuple midiFields{
    TextListField<MidiSettings>{
        .name = "inputs",
        .member = &MidiSettings::inputs,
        .description = "MIDI inputs to open, as the system names them; empty for all of them",
    },
};

/// The `[render]` settings the file can hold: the engine's own field, picked from its table.
/// `sampleRate` is left out on purpose: the audio device decides it live (asked for with
/// `audio.sampleRate`), and `piano-lab render --sample-rate` offline.
inline constexpr std::tuple renderFileFields{std::get<1>(engine_core::renderConfigFields)};

/// Every setting. The defaults are the built-in settings.
struct Settings {
    /// The piano. Not yet validated: the user decides the values and the device the sample rate,
    /// so whoever builds the piano validates it (`models::validate`) once it knows both.
    models::PianoConfig piano;
    AudioSettings audio;
    MidiSettings midi;
};

/// A curve's points as a value: [key, value] pairs, keys as MIDI note numbers (see
/// `engine_core::Curve`).
using CurvePoints = std::vector<std::vector<double>>;

/// One setting's value: a number, a text, a list of texts, or a curve. Counts (e.g.
/// `render.maxBlock`) are numbers too.
using Value = std::variant<double, std::string, std::vector<std::string>, CurvePoints>;

/// Settings by their full name, e.g. `{"string.gain": 0.5}`.
using Values = std::map<std::string, Value>;

/// The kind of value a setting holds.
enum class Kind : std::uint8_t {
    Number,   ///< a `double`
    Text,     ///< a `std::string`
    TextList, ///< a `std::vector<std::string>`
    Curve,    ///< `CurvePoints`
};

/// One setting, described for the web API and the UI.
struct SettingInfo {
    std::string name;             ///< full name, e.g. "string.gain"
    Kind kind = Kind::Number;     ///< the kind of `Value` it takes
    std::optional<double> min;    ///< numbers and curves: the smallest valid value
    std::optional<double> max;    ///< numbers and curves: the largest valid value
    std::string unit;             ///< e.g. "Hz"; empty when it has none
    std::string description;      ///< one line for people
    Value defaultValue;           ///< the built-in value
    bool integer = false;         ///< numbers only: whole numbers only
    bool restartsDevices = false; ///< changing it reopens the audio or MIDI devices
    /// Curves only: the two settings it replaces, by full name, a value at A0 and one at C8
    /// (e.g. "hammer.massLow" and "hammer.massHigh"), which a settings file written before curves
    /// may still hold. Empty for one that replaces nothing.
    std::vector<std::string> replaces;
};

/// Every setting the file can hold, in the order the file lists them. Generated from the field
/// tables.
[[nodiscard]] std::vector<SettingInfo> describeSettings();

/// A setting a section held in older versions but no longer uses.
struct RetiredSetting {
    std::string name;   ///< e.g. "bassInharmonicityA0"
    std::string reason; ///< why it's no longer used, for the message when a file still has it
};

/// One section of the settings file, described for whoever reads and writes the file.
struct SectionInfo {
    std::string name;     ///< e.g. "string"; its settings are named "string.gain", ...
    std::string about;    ///< one line on what it's for
    bool devices = false; ///< it sets up the audio or MIDI devices, not the piano
    /// A name people may expect to set in this section but can't, e.g. `sampleRate` in
    /// `[render]`; empty when there's none. The file reports it with `notSettableReason`.
    std::string notSettable;
    std::string notSettableReason; ///< why `notSettable` can't be set here
    /// Names this section held in older versions but no longer uses, e.g.
    /// `bassInharmonicityA0` in `[string]`, each with why: the file reports them so.
    std::vector<RetiredSetting> retired;
};

/// Every section of the settings file, in the order the file lists them.
[[nodiscard]] std::vector<SectionInfo> describeSections();

/// A preset: several settings chosen together, set at once, e.g. a whole piano's strings.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct PresetInfo {
    std::string name;  ///< e.g. "concertGrand"
    std::string title; ///< e.g. "Concert grand (Steinway D)", for people
    std::string about; ///< where it comes from, cited
    Values values;     ///< the settings it sets, by full name
};

/// Every preset: the string scales (`models::stringScales`), each setting every string-design
/// setting. The first is the built-in strings.
[[nodiscard]] std::vector<PresetInfo> describePresets();

/// Every setting of `settings` by its full name.
[[nodiscard]] Values valuesOf(const Settings& settings);

/// `current` with `changes` applied, or every problem with them: an unknown name ("unknown
/// setting 'string.gian'"), a value of the wrong kind ("string.gain: expected a number, found
/// text") or out of range ("string.gain: 2 is outside 0-1"). A bad change is rejected, so nothing
/// changes unless all of `changes` are valid.
[[nodiscard]] std::expected<Settings, std::vector<engine_core::Error>>
withChanges(const Settings& current, const Values& changes);

} // namespace pianolab::settings
