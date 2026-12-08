#include <pianolab/music_io/files.hpp>
#include <pianolab/render/render.hpp>

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace mio = pianolab::music_io;
namespace render = pianolab::render;

namespace {

/// A score playing A4 for one quarter note at 120 per minute, with `extra` before the note.
std::string scoreXml(std::string_view extra = "") {
    return std::string(R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
  <part id="P1"><measure number="1"><attributes><divisions>1</divisions></attributes>)") +
           std::string(extra) +
           R"(<note><pitch><step>A</step><octave>4</octave></pitch><duration>1</duration></note>
  </measure></part>
</score-partwise>)";
}

/// An empty folder for one test's files, under the system's temporary folder.
fs::path scratchFolder(std::string_view name) {
    const fs::path folder = fs::temp_directory_path() / "piano-lab-render-tests" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

/// Writes `text` to `path`.
void writeText(const fs::path& path, std::string_view text) {
    const auto* first = reinterpret_cast<const std::byte*>(text.data());
    REQUIRE(mio::writeBytes(path, std::span(first, text.size())));
}

/// The samples of the stereo WAV file at `path`, its two channels summed: what both ears hear.
std::vector<float> readWav(const fs::path& path) {
    const auto bytes = mio::readBytes(path);
    REQUIRE(bytes);
    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(
        new juce::MemoryInputStream(bytes->data(), bytes->size(), false), true));
    REQUIRE(reader != nullptr);
    REQUIRE(reader->numChannels == 2);
    const auto length = static_cast<int>(reader->lengthInSamples);
    juce::AudioBuffer<float> buffer(2, length);
    REQUIRE(reader->read(&buffer, 0, length, 0, true, true));
    std::vector<float> samples(static_cast<std::size_t>(length));
    for (int i = 0; i < length; ++i) {
        samples[static_cast<std::size_t>(i)] = buffer.getSample(0, i) + buffer.getSample(1, i);
    }
    return samples;
}

/// The arguments as a list, for `parseArguments`.
std::vector<std::string_view> args(std::initializer_list<std::string_view> list) {
    return list;
}

} // namespace

TEST_CASE("the output defaults to the input's path with .wav") {
    const auto options = render::parseArguments(args({"songs/piece.musicxml"}));

    REQUIRE(options);
    CHECK(options->input == fs::path("songs/piece.musicxml"));
    CHECK(options->output == fs::path("songs/piece.wav"));
    CHECK_FALSE(options->sampleRate);
}

TEST_CASE("options set the output and the sample rate") {
    const auto options =
        render::parseArguments(args({"--sample-rate", "44100", "in.mid", "-o", "out.wav"}));

    REQUIRE(options);
    CHECK(options->output == fs::path("out.wav"));
    CHECK(options->sampleRate == 44'100.0);
}

TEST_CASE("settings come on stdin, from piano-lab render, which reads --settings files") {
    const auto options = render::parseArguments(args({"in.mid", "--settings-stdin"}));
    REQUIRE(options);
    CHECK(options->settingsFromStdin);
    CHECK_FALSE(render::parseArguments(args({"in.mid"}))->settingsFromStdin);

    CHECK(render::parseArguments(args({"in.mid", "--settings", "bright.toml"})).error().message ==
          "--settings is read by 'piano-lab render', which passes the settings on: run that "
          "instead");
}

TEST_CASE("help needs no input") {
    const auto options = render::parseArguments(args({"--help"}));

    REQUIRE(options);
    CHECK(options->help);
}

TEST_CASE("bad arguments are errors saying what's wrong") {
    CHECK(render::parseArguments(args({})).error().message == "no input file given");
    CHECK(render::parseArguments(args({"a.mid", "--fast"})).error().message ==
          "unknown option '--fast'");
    CHECK(render::parseArguments(args({"a.mid", "-o"})).error().message == "-o needs a file name");
    CHECK(render::parseArguments(args({"a.mid", "--sample-rate", "48k"})).error().message ==
          "--sample-rate: '48k' isn't a whole number of hertz");
    CHECK(render::parseArguments(args({"a.mid", "b.mid"})).error().message ==
          "only one input file can be rendered at a time; got 'b.mid' too");
    CHECK(render::parseArguments(args({"a.wav"})).error().message ==
          "the output file would overwrite the input");
}

TEST_CASE("a score renders to a WAV that sounds, then falls silent") {
    const auto folder = scratchFolder("renders");
    writeText(folder / "a4.musicxml", scoreXml());

    const auto summary = render::renderFile({.input = folder / "a4.musicxml",
                                             .output = folder / "a4.wav",
                                             .sampleRate = std::nullopt,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});

    REQUIRE(summary);
    CHECK(summary->warnings.empty());
    const auto samples = readWav(folder / "a4.wav");
    // Half a second of note, then the release tail, well before the 30 s cap: a little longer
    // than the damped A4 alone, as the top strings, which have no dampers, ring on with it (6.6).
    CHECK(summary->seconds > 0.5);
    CHECK(summary->seconds < 4.0);
    CHECK(samples.size() == static_cast<std::size_t>(std::lround(summary->seconds * 48'000.0)));
    const float peak = std::ranges::max(samples, {}, [](float s) { return std::abs(s); });
    // The score has no dynamics, so it's mf (velocity 80): through the built-in touch, about 13 dB
    // below the loudest note's peak at the gain (1).
    CHECK(std::abs(peak) > 0.02F);
    CHECK(std::abs(samples.back()) < 1e-4F);
}

TEST_CASE("rendering the same file twice gives byte-identical WAVs") {
    const auto folder = scratchFolder("deterministic");
    writeText(folder / "a4.musicxml", scoreXml());

    REQUIRE(render::renderFile({.input = folder / "a4.musicxml",
                                .output = folder / "first.wav",
                                .sampleRate = std::nullopt,
                                .settings = {},
                                .settingsFromStdin = false,
                                .help = false}));
    REQUIRE(render::renderFile({.input = folder / "a4.musicxml",
                                .output = folder / "second.wav",
                                .sampleRate = std::nullopt,
                                .settings = {},
                                .settingsFromStdin = false,
                                .help = false}));

    const auto first = mio::readBytes(folder / "first.wav");
    const auto second = mio::readBytes(folder / "second.wav");
    REQUIRE(first);
    REQUIRE(second);
    CHECK(*first == *second);
}

TEST_CASE("unsupported notation is a warning, and the rest still renders") {
    const auto folder = scratchFolder("warnings");
    writeText(folder / "grace.musicxml",
              scoreXml("<note><grace/><pitch><step>B</step><octave>4</octave></pitch></note>"));

    const auto summary = render::renderFile({.input = folder / "grace.musicxml",
                                             .output = folder / "grace.wav",
                                             .sampleRate = std::nullopt,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});

    REQUIRE(summary);
    REQUIRE(summary->warnings.size() == 1);
    CHECK(summary->warnings[0].message.starts_with("grace notes are not supported yet"));
    CHECK(fs::exists(folder / "grace.wav"));
}

TEST_CASE("an invalid sample rate falls back to the built-in one, with a warning") {
    const auto folder = scratchFolder("sample-rate");
    writeText(folder / "a4.musicxml", scoreXml());

    const auto summary = render::renderFile({.input = folder / "a4.musicxml",
                                             .output = folder / "a4.wav",
                                             .sampleRate = 1'000.0,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});

    REQUIRE(summary);
    REQUIRE(summary->warnings.size() == 1);
    CHECK(summary->warnings[0].message.starts_with("render.sampleRate: 1000 Hz is outside"));
}

TEST_CASE("an unreadable input or unwritable output is an error, and nothing is written") {
    const auto folder = scratchFolder("errors");

    const auto missing = render::renderFile({.input = folder / "missing.mid",
                                             .output = folder / "missing.wav",
                                             .sampleRate = std::nullopt,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});
    REQUIRE_FALSE(missing);
    CHECK(missing.error().message.starts_with("can't read"));
    CHECK_FALSE(fs::exists(folder / "missing.wav"));

    writeText(folder / "notes.txt", "C4 E4 G4");
    const auto unknown = render::renderFile({.input = folder / "notes.txt",
                                             .output = folder / "notes.wav",
                                             .sampleRate = std::nullopt,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});
    REQUIRE_FALSE(unknown);
    CHECK(unknown.error().message.contains("unknown file type '.txt'"));

    writeText(folder / "a4.musicxml", scoreXml());
    const auto unwritable = render::renderFile({.input = folder / "a4.musicxml",
                                                .output = folder / "no-such-folder" / "a4.wav",
                                                .sampleRate = std::nullopt,
                                                .settings = {},
                                                .settingsFromStdin = false,
                                                .help = false});
    REQUIRE_FALSE(unwritable);
    CHECK(unwritable.error().message.starts_with("can't write"));
}

TEST_CASE("an output that names the input another way is refused, and the input is kept") {
    const auto folder = scratchFolder("overwrite");
    const std::string xml = scoreXml();
    writeText(folder / "a4.musicxml", xml);

    const auto summary = render::renderFile({.input = folder / "a4.musicxml",
                                             .output = folder / "." / "a4.musicxml",
                                             .sampleRate = std::nullopt,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});

    REQUIRE_FALSE(summary);
    CHECK(summary.error().message == "the output file would overwrite the input");
    const auto kept = mio::readBytes(folder / "a4.musicxml");
    REQUIRE(kept);
    CHECK(kept->size() == xml.size());
}

TEST_CASE("file names in any script work, given as UTF-8 arguments") {
    const auto folder = scratchFolder("unicode");
    const fs::path input = folder / fs::path(u8"月光 sonata.musicxml");
    writeText(input, scoreXml());
    const std::string inputUtf8 = mio::displayPath(input);
    const std::string outputUtf8 = mio::displayPath(folder / fs::path(u8"月光.wav"));

    const auto options = render::parseArguments(args({inputUtf8, "-o", outputUtf8}));
    REQUIRE(options);
    CHECK(options->input == input);

    const auto summary = render::renderFile(*options);

    REQUIRE(summary);
    CHECK(fs::exists(folder / fs::path(u8"月光.wav")));
}

TEST_CASE("rendering over an existing WAV replaces it and leaves no temporary file") {
    const auto folder = scratchFolder("replace");
    writeText(folder / "a4.musicxml", scoreXml());
    writeText(folder / "a4.wav", "old");
    const render::Options options{.input = folder / "a4.musicxml",
                                  .output = folder / "a4.wav",
                                  .sampleRate = std::nullopt,
                                  .settings = {},
                                  .settingsFromStdin = false,
                                  .help = false};

    REQUIRE(render::renderFile(options));

    CHECK_FALSE(readWav(folder / "a4.wav").empty());
    CHECK_FALSE(fs::exists(folder / "a4.wav.partial"));
}

TEST_CASE("a performance too long for one WAV file is refused before rendering") {
    const auto folder = scratchFolder("too-long");
    // At 384 kHz one WAV holds about 46 minutes. At 0.015 quarter notes per minute, the one
    // quarter note lasts 4000 s (67 minutes): within the 2-hour limit, but too long for a WAV.
    writeText(folder / "long.musicxml", scoreXml(R"(<sound tempo="0.015"/>)"));

    const auto summary = render::renderFile({.input = folder / "long.musicxml",
                                             .output = folder / "long.wav",
                                             .sampleRate = 384'000.0,
                                             .settings = {},
                                             .settingsFromStdin = false,
                                             .help = false});

    REQUIRE_FALSE(summary);
    CHECK(summary.error().message.starts_with("the performance is too long for one WAV file"));
    CHECK_FALSE(fs::exists(folder / "long.wav"));
}

TEST_CASE("the settings given are used, and their warnings reported first") {
    const auto folder = scratchFolder("given-settings");
    writeText(folder / "a4.musicxml", scoreXml());
    const auto renderWith = [&](const fs::path& output, render::GivenSettings settings) {
        return render::renderFile({.input = folder / "a4.musicxml",
                                   .output = output,
                                   .sampleRate = std::nullopt,
                                   .settings = std::move(settings),
                                   .settingsFromStdin = false,
                                   .help = false});
    };

    const auto loud = renderWith(folder / "loud.wav", {});
    const auto quiet = renderWith(
        folder / "quiet.wav",
        {.source = "D:/piano-lab/settings.toml",
         .values = {{"string.gain", 0.05}, {"midi.inputs", std::vector<std::string>{"Pads"}}},
         .warnings = {"settings.toml:4: unknown setting 'string.gian'; ignored"}});

    REQUIRE(loud);
    REQUIRE(quiet);
    CHECK(loud->settings.empty());
    CHECK(quiet->settings == "D:/piano-lab/settings.toml");
    REQUIRE_FALSE(quiet->warnings.empty());
    CHECK(quiet->warnings.front().message ==
          "settings.toml:4: unknown setting 'string.gian'; ignored");
    const auto peak = [](const std::vector<float>& samples) {
        return std::abs(std::ranges::max(samples, {}, [](float s) { return std::abs(s); }));
    };
    CHECK(peak(readWav(folder / "quiet.wav")) < peak(readWav(folder / "loud.wav")) / 2.0F);
}

TEST_CASE("settings given that aren't valid are refused, and nothing is written") {
    const auto folder = scratchFolder("bad-settings");
    writeText(folder / "a4.musicxml", scoreXml());

    const auto summary = render::renderFile(
        {.input = folder / "a4.musicxml",
         .output = folder / "a4.wav",
         .sampleRate = std::nullopt,
         .settings = {.source = "", .values = {{"string.gain", 20.0}}, .warnings = {}},
         .settingsFromStdin = false,
         .help = false});

    REQUIRE_FALSE(summary);
    CHECK(summary.error().message ==
          "the settings given aren't valid: string.gain: 20 is outside 0.001-10");
    CHECK_FALSE(fs::exists(folder / "a4.wav"));
}

TEST_CASE("the losses table has every key's partials, and refuses settings that aren't valid") {
    const auto json = render::lossesJson({});
    REQUIRE(json);
    std::size_t keys = 0;
    for (auto at = json->find("\"note\": "); at != std::string::npos;
         at = json->find("\"note\": ", at + 1)) {
        ++keys;
    }
    CHECK(keys == 88);
    CHECK(json->starts_with("[\n{\"note\": 21, \"partials\": [{\"number\": 1, \"hz\": "));
    CHECK(json->ends_with("]}\n]\n"));

    const auto refused =
        render::lossesJson({.source = "", .values = {{"string.gain", 20.0}}, .warnings = {}});
    REQUIRE_FALSE(refused);
    CHECK(refused.error().message ==
          "the settings given aren't valid: string.gain: 20 is outside 0.001-10");
}

TEST_CASE("the directivity has every band, with the lid the settings give") {
    const auto json = render::directivityJson(
        {.source = "", .values = {{"soundboard.lid", 0.0}}, .warnings = {}});
    REQUIRE(json);
    CHECK(json->starts_with("{\"lid\": 0, \"distance\": 20, \"azimuths\": [0, 10, 20, "));
    CHECK(json->find("\"elevations\": [-81, -63, -45, -27, -9, 9, 27, 45, 63, 81]") !=
          std::string::npos);
    std::size_t bands = 0;
    for (auto at = json->find("{\"hz\": "); at != std::string::npos;
         at = json->find("{\"hz\": ", at + 1)) {
        ++bands;
    }
    CHECK(bands == 8);
    CHECK(json->find("\n{\"hz\": 8000, \"watts\": ") != std::string::npos);
    CHECK(json->ends_with("]]}\n]}\n"));

    const auto refused = render::directivityJson(
        {.source = "", .values = {{"soundboard.lid", 3.0}}, .warnings = {}});
    REQUIRE_FALSE(refused);
}
