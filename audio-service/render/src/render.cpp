#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/performance.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/directivity.hpp>
#include <pianolab/models/hearing.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/music_io/files.hpp>
#include <pianolab/music_io/wav.hpp>
#include <pianolab/render/render.hpp>
#include <pianolab/settings/settings.hpp>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace pianolab::render {

using engine_core::Error;

namespace {

/// `text` as a whole number of hertz, or nothing if it isn't one.
std::optional<double> parseSampleRate(std::string_view text) {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return static_cast<double>(value);
}

/// The path named by UTF-8 `text`. (Constructing a path from `char` text would read it in the
/// system's code page on Windows, losing characters outside it.)
std::filesystem::path pathFromUtf8(std::string_view text) {
    return {std::u8string(text.begin(), text.end())};
}

/// True if `a` and `b` name the same existing file, however they're spelled.
bool sameFile(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code error; // e.g. one of them doesn't exist yet: then they can't be the same
    return std::filesystem::equivalent(a, b, error) && !error;
}

/// Adds `more` to the end of `warnings`.
void append(std::vector<Error>& warnings, std::vector<Error> more) {
    warnings.insert(warnings.end(), std::make_move_iterator(more.begin()),
                    std::make_move_iterator(more.end()));
}

} // namespace

std::expected<Options, Error> parseArguments(std::span<const std::string_view> arguments) {
    Options options;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string_view argument = arguments[index];
        const bool hasValue = index + 1 < arguments.size();
        if (argument == "-h" || argument == "--help") {
            options.help = true;
        } else if (argument == "-o" || argument == "--out") {
            if (!hasValue) {
                return std::unexpected(Error{std::format("{} needs a file name", argument)});
            }
            options.output = pathFromUtf8(arguments[++index]);
        } else if (argument == "--settings") {
            return std::unexpected(
                Error{"--settings is read by 'piano-lab render', which passes the settings on: "
                      "run that instead"});
        } else if (argument == "--settings-stdin") {
            options.settingsFromStdin = true;
        } else if (argument == "--sample-rate") {
            if (!hasValue) {
                return std::unexpected(Error{"--sample-rate needs a value in hertz"});
            }
            const std::string_view value = arguments[++index];
            options.sampleRate = parseSampleRate(value);
            if (!options.sampleRate) {
                return std::unexpected(
                    Error{std::format("--sample-rate: '{}' isn't a whole number of hertz", value)});
            }
        } else if (argument.starts_with('-')) {
            return std::unexpected(Error{std::format("unknown option '{}'", argument)});
        } else if (!options.input.empty()) {
            return std::unexpected(Error{std::format(
                "only one input file can be rendered at a time; got '{}' too", argument)});
        } else {
            options.input = pathFromUtf8(argument);
        }
    }

    if (options.help) {
        return options;
    }
    if (options.input.empty()) {
        return std::unexpected(Error{"no input file given"});
    }
    if (options.output.empty()) {
        options.output = std::filesystem::path(options.input).replace_extension(".wav");
    }
    if (options.output == options.input) {
        return std::unexpected(Error{"the output file would overwrite the input"});
    }
    return options;
}

std::expected<Summary, Error> renderFile(const Options& options) {
    if (options.output == options.input || sameFile(options.output, options.input)) {
        return std::unexpected(Error{"the output file would overwrite the input"});
    }
    const auto chosen = settings::withChanges(settings::Settings{}, options.settings.values);
    if (!chosen) {
        std::string reasons;
        for (const auto& error : chosen.error()) {
            reasons += (reasons.empty() ? "" : "; ") + error.message;
        }
        return std::unexpected(Error{std::format("the settings given aren't valid: {}", reasons)});
    }
    Summary summary{.output = options.output,
                    .seconds = 0.0,
                    .settings = options.settings.source,
                    .warnings = {}};
    for (const auto& warning : options.settings.warnings) {
        summary.warnings.push_back(Error{warning});
    }

    auto reading = music_io::readMusicFile(options.input);
    if (!reading) {
        return std::unexpected(reading.error());
    }
    append(summary.warnings, std::move(reading->warnings));

    auto performance = engine_core::validate(reading->performance);
    append(summary.warnings, std::move(performance.errors));

    models::PianoConfig config = chosen->piano;
    if (options.sampleRate) {
        config.render.sampleRate = *options.sampleRate;
    }
    config.render.vectorUnit = options.vectorUnit;
    auto piano = models::validate(config);
    append(summary.warnings, std::move(piano.errors));

    // The board first: its strings end on it (step 6.4). Solving takes a second or a few.
    const auto board = models::solveBoardModes(piano.config->soundboard, piano.config->string);
    if (!board) {
        summary.warnings.push_back(Error{"the soundboard can't be solved (its outline crosses "
                                         "itself or leaves no board inside), "
                                         "so its strings end on its plain spruce"});
    }
    auto keyboard = models::makePianoKeyboard(piano.config, board ? &*board : nullptr);
    const auto render = engine_core::validPart(piano.config, &models::PianoConfig::render);
    const double sampleRate = render->sampleRate;

    // Refuse up front, before allocating, a render that might not fit in one WAV file.
    const double longest =
        (engine_core::lastEventSeconds(performance.config) + maxTailSeconds) * sampleRate +
        static_cast<double>(render->maxBlock);
    if (longest > static_cast<double>(music_io::maxWavSamples)) {
        return std::unexpected(Error{std::format(
            "the performance is too long for one WAV file at {} Hz (its last event is at {} s; "
            "the limit is about {} s including the release); try a lower --sample-rate",
            engine_core::formatValue(sampleRate),
            engine_core::formatValue(engine_core::lastEventSeconds(performance.config)),
            engine_core::formatValue(
                std::floor(static_cast<double>(music_io::maxWavSamples) / sampleRate)))});
    }

    const auto events = engine_core::toTimedEvents(performance.config, render);
    const auto maxTail = static_cast<std::size_t>(std::llround(maxTailSeconds * sampleRate));
    const auto result = engine_core::renderUntilSilent(keyboard, events, maxTail);

    if (result.stoppedAtCap) {
        summary.warnings.push_back({std::format(
            "the piano was still sounding {} s after the last event; stopped there (a note that "
            "is never released?)",
            engine_core::formatValue(maxTailSeconds))});
    }
    if (keyboard.diagnostics.total > 0) {
        summary.warnings.push_back(
            {std::format("the engine recovered from {} problems while rendering; the last: {}",
                         keyboard.diagnostics.total, keyboard.diagnostics.last)});
    }

    const auto wav = music_io::encodeWav(result.samples.left, result.samples.right, sampleRate);
    if (!wav) {
        return std::unexpected(wav.error());
    }
    if (auto written = music_io::writeBytes(options.output, *wav); !written) {
        return std::unexpected(written.error());
    }
    summary.seconds = static_cast<double>(result.samples.size()) / sampleRate;
    return summary;
}

namespace {

/// The settings given over the built-in ones, checked, or why they aren't valid.
std::expected<settings::Settings, Error> chosenSettings(const GivenSettings& settings) {
    auto chosen = settings::withChanges(settings::Settings{}, settings.values);
    if (!chosen) {
        std::string reasons;
        for (const auto& error : chosen.error()) {
            reasons += (reasons.empty() ? "" : "; ") + error.message;
        }
        return std::unexpected(Error{std::format("the settings given aren't valid: {}", reasons)});
    }
    return std::move(*chosen);
}

/// A number JSON can hold: null where it isn't finite, which JSON has no way to write.
std::string jsonNumber(double value, int places) {
    return std::isfinite(value) ? std::format("{:.{}f}", value, places) : std::string("null");
}

} // namespace

std::expected<std::string, Error> lossesJson(const GivenSettings& settings) {
    const auto chosen = chosenSettings(settings);
    if (!chosen) {
        return std::unexpected(chosen.error());
    }
    const auto piano = models::validate(chosen->piano);
    const auto board = models::solveBoardModes(piano.config->soundboard, piano.config->string);
    const auto table = models::lossesTable(piano.config, board ? &*board : nullptr);
    // Nepers per second to decibels per second: 20 log10(e).
    const double decibels = 20.0 / std::numbers::ln10;
    const auto number = jsonNumber;
    std::string json = "[";
    for (const auto& key : table) {
        json += std::format("{}\n{{\"note\": {}, \"partials\": [", json.size() > 1 ? "," : "",
                            key.note);
        bool first = true;
        for (const auto& partial : key.partials) {
            const auto& own = partial.ownString;
            json += std::format(
                "{}{{\"number\": {}, \"hz\": {}, \"air\": {}, \"steel\": {}, \"heat\": {}, "
                "\"bridge\": {}, \"struck\": {}}}",
                first ? "" : ", ", partial.number, number(partial.frequency, 2),
                number(own.air * decibels, 3), number(own.steel * decibels, 3),
                number(own.heat * decibels, 3), number(own.bridge * decibels, 3),
                number(partial.struck * decibels, 3));
            first = false;
        }
        json += "]}";
    }
    json += "\n]\n";
    return json;
}

std::expected<std::string, Error> directivityJson(const GivenSettings& settings) {
    const auto chosen = chosenSettings(settings);
    if (!chosen) {
        return std::unexpected(chosen.error());
    }
    const auto piano = models::validate(chosen->piano);
    const auto& board = piano.config->soundboard;
    const auto modes = models::solveBoardModes(board, piano.config->string);
    if (!modes) {
        return std::unexpected(Error{"the soundboard's modes can't be solved for these settings"});
    }
    const auto layout = models::layOutSoundboard(board, piano.config->string);
    const auto d = models::directivityOf(*modes, models::lidFor(board, layout), board.rimDepth);
    const auto list = [](const std::vector<double>& values) {
        std::string text = "[";
        for (std::size_t i = 0; i < values.size(); ++i) {
            text += std::format("{}{}", i > 0 ? ", " : "", jsonNumber(values[i], 0));
        }
        return text + "]";
    };
    std::string json = std::format(
        R"({{"lid": {}, "distance": {}, "azimuths": {}, "elevations": {}, "bands": [)", board.lid,
        jsonNumber(models::directivityDistance, 0), list(d.azimuths), list(d.elevations));
    for (std::size_t b = 0; b < d.index.size(); ++b) {
        json += std::format("{}\n{{\"hz\": {}, \"watts\": {}, \"index\": [", b > 0 ? "," : "",
                            jsonNumber(models::directivityBands.at(b), 0),
                            std::isfinite(d.power.at(b)) ? std::format("{:.6g}", d.power.at(b))
                                                         : std::string("null"));
        for (std::size_t e = 0; e < d.elevations.size(); ++e) {
            json += e > 0 ? ", [" : "[";
            for (std::size_t a = 0; a < d.azimuths.size(); ++a) {
                json += std::format("{}{}", a > 0 ? ", " : "",
                                    jsonNumber(d.index[b][(e * d.azimuths.size()) + a], 2));
            }
            json += ']';
        }
        json += "]}";
    }
    json += "\n]}\n";
    return json;
}

} // namespace pianolab::render
