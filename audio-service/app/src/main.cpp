// piano-lab-audio: the audio service's program. Its subcommands are its roles:
//   piano-lab-audio run           run the piano live, driven over the service pipe (stdin/stdout)
//   piano-lab-audio render ...    render a music file to WAV, fast and offline
//   piano-lab-audio schema        print the settings it takes, for the web server's settings layer
//   piano-lab-audio losses ...    print where each key's partials lose their energy, as JSON
//   piano-lab-audio directivity . print where the piano's sound goes, by octave band, as JSON

#include <pianolab/engine_core/render_config.hpp>
#include <pianolab/live/pipe_io.hpp>
#include <pianolab/live/server.hpp>
#include <pianolab/live/service.hpp>
#include <pianolab/logging/log.hpp>
#include <pianolab/music_io/files.hpp>
#include <pianolab/pipe/messages.hpp>
#include <pianolab/render/render.hpp>
#include <pianolab/settings/settings.hpp>

#include <juce_core/juce_core.h>

#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

/// The program's help text.
constexpr std::string_view usage = R"(usage: piano-lab-audio <command> [options]

The audio service of piano-lab, a physically modelled piano. piano-lab's web server runs it;
running it yourself is for development and debugging.

commands:
  run             run the piano until Ctrl+C or until its input ends: takes service pipe
                  commands (JSON-RPC 2.0, one per line) on stdin, answering and reporting on
                  stdout. The first must be settings.init, with the settings to start with
                  (e.g. {"jsonrpc":"2.0","id":1,"method":"settings.init","params":{}} for the
                  built-in ones); then it opens the devices and plays from the MIDI inputs
  render <input> [-o <output.wav>] [--sample-rate <hz>] [--settings-stdin]
                  render a MIDI or MusicXML file to a WAV file, with no audio device; with
                  --settings-stdin, the settings come as JSON on stdin (as 'piano-lab render'
                  sends them), and otherwise it uses the built-in settings
  schema          print the settings it takes (its sections of settings.toml), as JSON
  losses [--settings-stdin]
                  print, as JSON, where each key's first 8 partials lose their energy (to the
                  air, the steel, its heat and the bridge, and as a struck unison), in dB/s;
                  with --settings-stdin, for the settings on stdin (as 'piano-lab losses'
                  sends them), and otherwise for the built-in settings
  directivity [--settings-stdin]
                  print, as JSON, how strongly the piano sends each octave band each way, 20 m
                  out (its board, round its rim and off its lid), and how much in all; with
                  --settings-stdin, for the settings on stdin, and otherwise the built-in ones

It never reads or writes settings.toml: piano-lab's web server does, and passes the settings
on. Logs go to the logs folder next to piano-lab-audio, recordings to the recordings folder.

Run 'piano-lab-audio render --help' for more on rendering.
)";

/// Set when the user asks the server to stop (Ctrl+C). Lock-free, so a signal handler may set it.
std::atomic<bool> stopRequested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

/// Signal handler for Ctrl+C and termination requests: asks the server to stop.
extern "C" void requestStop(int /*signal*/) {
    stopRequested.store(true);
}

/// The folder piano-lab is installed in: the one holding the program. Its logs and recordings
/// live here (and its settings, which the web server reads), so everything it writes is in one
/// place.
std::filesystem::path installFolder() {
    const juce::File program = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    const std::string text = program.getParentDirectory().getFullPathName().toStdString();
    return {std::u8string(text.begin(), text.end())};
}

/// The settings `piano-lab render` passes on stdin, or why they can't be read.
std::expected<pianolab::render::GivenSettings, std::string> settingsFromStdin() {
    const std::string text{std::istreambuf_iterator<char>(std::cin),
                           std::istreambuf_iterator<char>()};
    auto read = pianolab::pipe::readRenderSettings(text);
    if (!read) {
        return std::unexpected(std::move(read.error()));
    }
    return pianolab::render::GivenSettings{.source = std::move(read->source),
                                           .values = std::move(read->values),
                                           .warnings = std::move(read->warnings)};
}

/// `piano-lab-audio render <arguments>`: renders a file and returns the exit code: 0 when a WAV was
/// written (warnings on stderr), 1 when nothing was written.
int runRender(std::span<const std::string_view> arguments) {
    auto options = pianolab::render::parseArguments(arguments);
    if (!options) {
        std::cerr << "error: " << options.error().message << "\n\n" << pianolab::render::usage;
        return 1;
    }
    if (options->help) {
        std::cout << pianolab::render::usage;
        return 0;
    }

    if (options->settingsFromStdin) {
        auto given = settingsFromStdin();
        if (!given) {
            std::cerr << "error: --settings-stdin: " << given.error() << '\n';
            return 1;
        }
        options->settings = std::move(*given);
    }

    options->vectorUnit = juce::SystemStats::hasAVX2() ? pianolab::engine_core::VectorUnit::Avx2
                                                       : pianolab::engine_core::VectorUnit::Plain;
    const auto summary = pianolab::render::renderFile(*options);
    if (!summary) {
        std::cerr << "error: " << summary.error().message << '\n';
        return 1;
    }
    for (const auto& warning : summary->warnings) {
        std::cerr << "warning: " << warning.message << '\n';
    }
    const std::size_t issues = summary->warnings.size();
    const std::string settings = summary->settings.empty() ? std::string("the built-in settings")
                                                           : "settings from " + summary->settings;
    std::cout << std::format("wrote {} ({:.2f} s) with {}; {} issue{} reported\n",
                             pianolab::music_io::displayPath(summary->output), summary->seconds,
                             settings, issues, issues == 1 ? "" : "s");
    return 0;
}

/// `piano-lab-audio losses|directivity [--settings-stdin]`: prints `json` of the settings
/// (`lossesJson` or `directivityJson`) and returns the exit code.
int printWithSettings(bool settingsGiven, std::expected<std::string, pianolab::engine_core::Error> (
                                              *json)(const pianolab::render::GivenSettings&)) {
    pianolab::render::GivenSettings settings;
    if (settingsGiven) {
        auto given = settingsFromStdin();
        if (!given) {
            std::cerr << "error: --settings-stdin: " << given.error() << '\n';
            return 1;
        }
        settings = std::move(*given);
    }
    for (const auto& warning : settings.warnings) {
        std::cerr << "warning: " << warning << '\n';
    }
    const auto printed = json(settings);
    if (!printed) {
        std::cerr << "error: " << printed.error().message << '\n';
        return 1;
    }
    std::cout << *printed;
    return 0;
}

/// Where the audio service's log file goes: `logs/piano-lab-audio.log` in the install folder.
std::filesystem::path logFile() {
    return installFolder() / "logs" / "piano-lab-audio.log";
}

/// `piano-lab-audio run`: runs the piano until Ctrl+C or until stdin ends. Returns the exit
/// code, 0.
int runAudioService() {
    const auto file = logFile();
    auto standard = pianolab::logging::makeStandardLog({.file = file});
    // Everything at info level and above also reaches the web server, as `log` events.
    const pianolab::live::ServiceLogs logs =
        pianolab::live::withLogEvents(standard ? *standard : pianolab::logging::makeConsoleLog(),
                                      pianolab::logging::LogLevel::Info);
    if (standard) {
        pianolab::logging::info(logs.log, "log file: {}", pianolab::music_io::displayPath(file));
    } else {
        pianolab::logging::warning(logs.log, "{}; logging to the console only",
                                   standard.error().message);
    }

    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
#ifdef SIGBREAK
    std::signal(SIGBREAK, requestStop); // Ctrl+Break, and closing the console window, on Windows
#endif
    pianolab::live::runService(
        {.recordingsFolder = installFolder() / "recordings", .version = PIANOLAB_VERSION}, logs,
        stopRequested);
    return 0;
}

/// Runs the command line (UTF-8, without the program name) and returns the exit code.
int run(std::span<const std::string_view> arguments) {
    try {
        if (arguments.empty()) {
            std::cerr << usage;
            return 1;
        }
        const std::string_view command = arguments.front();
        const auto rest = arguments.subspan(1);
        if (command == "-h" || command == "--help" || command == "help") {
            std::cout << usage;
            return 0;
        }
        if (command == "render") {
            return runRender(rest);
        }
        if (command == "schema" && rest.empty()) {
            std::cout << pianolab::pipe::schemaText(pianolab::live::settingsSchema()) << '\n';
            return 0;
        }
        if (command == "losses" || command == "directivity") {
            if (!rest.empty() && (rest.size() != 1 || rest.front() != "--settings-stdin")) {
                std::cerr << std::format("error: '{}' takes only --settings-stdin\n\n", command)
                          << usage;
                return 1;
            }
            return printWithSettings(!rest.empty(), command == "losses"
                                                        ? &pianolab::render::lossesJson
                                                        : &pianolab::render::directivityJson);
        }
        if (command == "run" && rest.empty()) {
            return runAudioService();
        }
        if (command == "run" || command == "schema") {
            std::cerr << std::format("error: '{}' takes no arguments\n\n", command) << usage;
            return 1;
        }
        std::cerr << std::format("error: unknown command '{}'\n\n", command) << usage;
        return 1;
    } catch (const std::exception& e) {
        // The one catch-all at the program's edge (coding style, rule 8). C I/O here, because it
        // never throws: an exception can't escape main.
        // NOLINTNEXTLINE(modernize-use-std-print)
        std::fprintf(stderr, "error: %s\n", e.what());
    } catch (...) {
        std::fputs("error: unknown exception\n", stderr);
    }
    return 1;
}

/// The program's arguments after its name, converted to UTF-8 text.
template <typename C> std::vector<std::string> utf8Arguments(int argc, C** argv) {
    std::vector<std::string> arguments;
    for (const C* argument :
         std::span(argv, static_cast<std::size_t>(argc)).subspan(argc > 0 ? 1 : 0)) {
        const std::u8string text = std::filesystem::path(argument).u8string();
        arguments.emplace_back(text.begin(), text.end());
    }
    return arguments;
}

/// Runs the command line already converted to UTF-8.
int runUtf8(const std::vector<std::string>& arguments) {
    const std::vector<std::string_view> views(arguments.begin(), arguments.end());
    return run(views);
}

} // namespace

#ifdef _WIN32
/// Entry point on Windows: `wmain` receives the arguments as UTF-16, so file names with any
/// characters arrive intact (plain `main` would get them in the system's code page).
int wmain(int argc, wchar_t** argv) {
    try {
        return runUtf8(utf8Arguments(argc, argv));
    } catch (...) {
        std::fputs("error: couldn't read the command line\n", stderr);
        return 1;
    }
}
#else
/// Entry point: the arguments arrive as UTF-8 on Linux and macOS.
int main(int argc, char** argv) {
    try {
        return runUtf8(utf8Arguments(argc, argv));
    } catch (...) {
        std::fputs("error: couldn't read the command line\n", stderr);
        return 1;
    }
}
#endif
