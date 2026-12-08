#pragma once

#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/settings/settings.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// `piano-lab render`: renders a music file with the piano engine to a WAV file, with no audio
/// device. Built for AI agents and tests: deterministic, and it never stops for a problem it can
/// work around.
namespace pianolab::render {

/// The command's help text.
inline constexpr std::string_view usage =
    R"(usage: piano-lab render <input> [-o <output.wav>] [--sample-rate <hz>] [--settings <file>]

Renders a music file with the piano engine to a WAV file (32-bit float, stereo). The render runs
until the piano falls silent after the last note. The piano sounds as it does live: it uses the
piano settings in settings.toml, next to piano-lab, if there is one.

  <input>              a MIDI file (.mid, .midi) or MusicXML score (.musicxml, .xml, .mxl)
  -o, --out <file>     where to write the WAV (default: the input's path with .wav)
  --sample-rate <hz>   the sample rate in hertz, a whole number (default: 48000)
  --settings <file>    use this settings file instead of piano-lab's own settings.toml
  -h, --help           show this help

Anything that had to be skipped or fixed is reported on stderr, one line each. The exit code is
0 when a WAV was written, and 1 when nothing could be written.
)";

/// The settings to render with. `piano-lab render` reads them from the settings file, with the
/// web server's settings layer, and passes them on (see `--settings-stdin`); the renderer never
/// reads the file itself.
// std::map's move constructor may allocate on MSVC, so it can only throw when out of memory.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct GivenSettings {
    /// Where they came from, for the summary; empty for the built-in settings.
    std::string source;
    /// Settings by name over the built-in ones; only the piano's sections matter here.
    settings::Values values;
    /// Problems the settings layer found in the file, reported with the render's own.
    std::vector<std::string> warnings;
};

/// What to render, from the command line.
// Holds a `GivenSettings`: see there.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct Options {
    std::filesystem::path input;
    std::filesystem::path output;
    std::optional<double> sampleRate; ///< hertz; the built-in setting when not given
    /// The vector instructions the engine may use: not an argument, but what the CPU has, which
    /// the program asks (standard C++ can't). Plain or not, the WAV is the same.
    engine_core::VectorUnit vectorUnit = engine_core::VectorUnit::Plain;
    /// The settings, read from stdin (`--settings-stdin`) once the arguments are parsed. Left
    /// empty, the built-in settings.
    GivenSettings settings;
    /// `--settings-stdin`: the settings come as JSON on stdin (`pipe::RenderSettings`), from
    /// `piano-lab render`.
    bool settingsFromStdin = false;
    bool help = false; ///< show the help text instead of rendering
};

/// Parses the command-line arguments (without the program name). Returns an `Error` saying
/// what's wrong for anything it can't make sense of: a missing input, an unknown option, a
/// missing or malformed value, or an output path that would overwrite the input. `--settings` is
/// refused: `piano-lab render` reads that file and passes the settings on.
[[nodiscard]] std::expected<Options, engine_core::Error>
parseArguments(std::span<const std::string_view> arguments);

/// How long a render may continue after the last event before it's cut off, in seconds.
inline constexpr double maxTailSeconds = 30.0;

/// What a finished render did.
struct Summary {
    std::filesystem::path output;
    double seconds = 0.0; ///< the length of the WAV written
    std::string settings; ///< where the settings came from (`GivenSettings::source`)
    std::vector<engine_core::Error> warnings; ///< everything skipped or fixed along the way
};

/// Reads the input file, renders it until the piano falls silent (at most `maxTailSeconds` after
/// the last event), and writes the WAV. The piano uses `options.settings` over the built-in
/// settings.
///
/// Problems it can work around (unsupported notation, invalid events, the warnings given with
/// the settings, a render cut off at the cap) become warnings. Returns an `Error`, having written
/// nothing, when the output names the input file (however it's spelled), the settings given
/// aren't valid, the input can't be read, the render would be too long for one WAV file (checked
/// before rendering), or the output can't be written.
[[nodiscard]] std::expected<Summary, engine_core::Error> renderFile(const Options& options);

/// Every key's partials' losses taken apart (`models::lossesTable`), with `settings` over the
/// built-in ones, as JSON: an array of keys, `{"note": 21, "partials": [...]}`, each partial
/// `{"number": 1, "hz": ..., "air": ..., "steel": ..., "heat": ..., "bridge": ..., "struck": ...}`,
/// the losses in dB per second: one string's own, to the air, its steel's viscoelasticity, its
/// heat and the bridge, and the struck unison's, its strings moving together. Returns an
/// `Error` when the settings aren't valid.
[[nodiscard]] std::expected<std::string, engine_core::Error>
lossesJson(const GivenSettings& settings);

/// Where the piano's sound goes (`models::directivityOf`), with `settings` over the built-in ones,
/// as JSON: `{"lid": 2, "distance": 20, "azimuths": [...], "elevations": [...], "bands": [...]}`,
/// `lid` the `soundboard.lid` setting (an upright has no lid over its board, whatever it says),
/// the directions in degrees, each band `{"hz": 63, "watts": ..., "index": [[...], ...]}`, its
/// index in dB against its average, a row per elevation and a column per azimuth (null where
/// nothing reaches), and its power with every mode at 1 m/s. Returns an `Error` when the settings
/// aren't valid or the board can't be solved. Takes a few seconds.
[[nodiscard]] std::expected<std::string, engine_core::Error>
directivityJson(const GivenSettings& settings);

} // namespace pianolab::render
