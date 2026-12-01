#include <pianolab/engine_core/error.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/settings/settings.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace settings = pianolab::settings;

namespace {

/// The messages of `errors`, for comparing in one check.
std::vector<std::string> messages(const std::vector<pianolab::engine_core::Error>& errors) {
    std::vector<std::string> result;
    result.reserve(errors.size());
    for (const auto& error : errors) {
        result.push_back(error.message);
    }
    return result;
}

} // namespace

TEST_CASE("out-of-range values are replaced by validation, which names the setting") {
    settings::Settings given;
    given.piano.string.attackT60 = -0.1;
    given.audio.sampleRate = 1.0;
    const auto piano = pianolab::models::validate(given.piano);
    CHECK(messages(piano.errors) ==
          std::vector<std::string>{"string.attackT60: -0.1 s is outside 0.0005-1 s; using the "
                                   "default 0.005 s"});
    const auto audio = settings::validate(given.audio);
    CHECK(messages(audio.errors) ==
          std::vector<std::string>{"audio.sampleRate: 1 Hz is outside 8000-384000 Hz; using the "
                                   "default 48000 Hz"});
    CHECK(audio.config->sampleRate == 48'000.0);
}

TEST_CASE("every setting is described, in the file's order") {
    const auto infos = settings::describeSettings();
    REQUIRE(infos.size() == 27);
    CHECK(infos.front().name == "audio.type");
    CHECK(infos.back().name == "render.maxBlock");

    const auto find = [&](std::string_view name) {
        const auto info = std::ranges::find(infos, name, &settings::SettingInfo::name);
        REQUIRE(info != infos.end());
        return *info;
    };
    const auto gain = find("string.gain");
    CHECK(gain.kind == settings::Kind::Number);
    CHECK(gain.min == 0.0);
    CHECK(gain.max == 1.0);
    CHECK(std::get<double>(gain.defaultValue) == pianolab::models::StringConfig{}.gain);
    CHECK_FALSE(gain.integer);
    CHECK_FALSE(gain.restartsDevices);

    const auto damper = find("string.highestDamper");
    CHECK(damper.integer);
    CHECK(std::get<double>(damper.defaultValue) == 90.0);

    const auto bufferSize = find("audio.bufferSize");
    CHECK(bufferSize.integer);
    CHECK(bufferSize.unit == "samples");
    CHECK(bufferSize.restartsDevices);

    const auto inputs = find("midi.inputs");
    CHECK(inputs.kind == settings::Kind::TextList);
    CHECK_FALSE(inputs.min.has_value());
    CHECK(inputs.restartsDevices);
    CHECK(find("audio.output").kind == settings::Kind::Text);
}

TEST_CASE("every section is described, in the file's order") {
    const auto sections = settings::describeSections();
    std::vector<std::string> names;
    names.reserve(sections.size());
    for (const auto& section : sections) {
        names.push_back(section.name);
    }
    CHECK(names ==
          std::vector<std::string>{"audio", "midi", "tuning", "string", "hammer", "render"});
    CHECK(sections[0].devices);
    CHECK(sections[1].devices);
    CHECK_FALSE(sections[2].devices);
    CHECK(sections[5].notSettable == "sampleRate");
    CHECK(sections[5].notSettableReason.contains("audio.sampleRate"));
    CHECK(sections[0].notSettable.empty());

    // Each setting belongs to one of them.
    for (const auto& info : settings::describeSettings()) {
        INFO(info.name);
        CHECK(std::ranges::contains(names, info.name.substr(0, info.name.find('.'))));
    }
}

TEST_CASE("values are read by name") {
    settings::Settings current;
    current.piano.tuning.a4Hz = 442.0;
    current.audio.bufferSize = 128;
    current.midi.inputs = {"Pads"};
    const auto values = settings::valuesOf(current);
    CHECK(values.size() == settings::describeSettings().size());
    CHECK(std::get<double>(values.at("tuning.a4Hz")) == 442.0);
    CHECK(std::get<double>(values.at("audio.bufferSize")) == 128.0);
    CHECK(std::get<std::string>(values.at("audio.type")).empty());
    CHECK(std::get<std::vector<std::string>>(values.at("midi.inputs")) ==
          std::vector<std::string>{"Pads"});
}

TEST_CASE("valid changes are applied by name") {
    const auto changed = settings::withChanges(
        {}, {{"string.gain", 0.5},
             {"render.maxBlock", 256.0},
             {"audio.type", std::string("ASIO")},
             {"midi.inputs", std::vector<std::string>{"Digital Piano", "Pads"}}});
    REQUIRE(changed);
    CHECK(changed->piano.string.gain == 0.5);
    CHECK(changed->piano.render.maxBlock == 256);
    CHECK(changed->audio.type == "ASIO");
    CHECK(changed->midi.inputs == std::vector<std::string>{"Digital Piano", "Pads"});
    CHECK(changed->piano.tuning.a4Hz == pianolab::models::PianoConfig{}.tuning.a4Hz);
}

TEST_CASE("bad changes are rejected together, each with its reason") {
    const auto changed = settings::withChanges({}, {{"string.gain", 2.0},
                                                    {"string.gian", 0.5},
                                                    {"tuning.a4Hz", std::string("high")},
                                                    {"audio.sampleRate", 1.0},
                                                    {"audio.bufferSize", 64.5},
                                                    {"render.maxBlock", 0.0},
                                                    {"render.sampleRate", 44'100.0},
                                                    {"audio.output", 3.0},
                                                    {"midi.inputs", std::string("Pads")}});
    REQUIRE_FALSE(changed);
    CHECK(messages(changed.error()) ==
          std::vector<std::string>{
              "audio.output: expected text, found a number",
              "audio.sampleRate: 1 Hz is outside 8000-384000 Hz",
              "audio.bufferSize: expected a whole number, 0 or more, found 64.5",
              "midi.inputs: expected a list of names, found text",
              "tuning.a4Hz: expected a number, found text",
              "string.gain: 2 is outside 0-1",
              "render.maxBlock: 0 samples is outside 1-8192 samples",
              "unknown setting 'render.sampleRate'",
              "unknown setting 'string.gian'",
          });
}

TEST_CASE("numbers that can't be valid are rejected, not converted") {
    for (const double bad : {-1.0, 1e300, std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity()}) {
        INFO(bad);
        CHECK_FALSE(settings::withChanges({}, {{"render.maxBlock", bad}}));
        CHECK_FALSE(settings::withChanges({}, {{"string.gain", bad}}));
    }
    const auto huge = settings::withChanges({}, {{"audio.bufferSize", 1e20}});
    REQUIRE_FALSE(huge);
    CHECK(messages(huge.error()) ==
          std::vector<std::string>{"audio.bufferSize: 1e+20 samples is outside 0-8192 samples"});
}
