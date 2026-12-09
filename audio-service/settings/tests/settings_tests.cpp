#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_scales.hpp>
#include <pianolab/settings/settings.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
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
    given.piano.string.releaseT60 = -0.1;
    given.audio.sampleRate = 1.0;
    const auto piano = pianolab::models::validate(given.piano);
    CHECK(messages(piano.errors) ==
          std::vector<std::string>{"string.releaseT60: -0.1 s is outside 0.01-30 s; using the "
                                   "default 0.25 s"});
    const auto audio = settings::validate(given.audio);
    CHECK(messages(audio.errors) ==
          std::vector<std::string>{"audio.sampleRate: 1 Hz is outside 8000-384000 Hz; using the "
                                   "default 48000 Hz"});
    CHECK(audio.config->sampleRate == 48'000.0);
}

TEST_CASE("every setting is described, in the file's order") {
    const auto infos = settings::describeSettings();
    REQUIRE(infos.size() == 70);
    CHECK(infos.front().name == "audio.type");
    CHECK(infos.back().name == "render.maxBlock");

    const auto find = [&](std::string_view name) {
        const auto info = std::ranges::find(infos, name, &settings::SettingInfo::name);
        REQUIRE(info != infos.end());
        return *info;
    };
    const auto gain = find("string.gain");
    CHECK(gain.kind == settings::Kind::Number);
    CHECK(gain.min == 0.001);
    CHECK(gain.max == 10.0);
    CHECK(std::get<double>(gain.defaultValue) == pianolab::models::StringConfig{}.gain);
    CHECK_FALSE(gain.integer);
    CHECK_FALSE(gain.restartsDevices);

    const auto upright = find("soundboard.upright");
    CHECK(upright.integer);
    CHECK(upright.min == 0.0);
    CHECK(upright.max == 1.0);
    CHECK(std::get<double>(upright.defaultValue) == 0.0);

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

    const auto mass = find("hammer.mass");
    CHECK(mass.kind == settings::Kind::Curve);
    CHECK(mass.min == 0.5);
    CHECK(mass.max == 50.0);
    CHECK(mass.unit == "g");
    CHECK(std::get<settings::CurvePoints>(mass.defaultValue) ==
          settings::CurvePoints{{21.0, 10.71},
                                {33.0, 10.02},
                                {45.0, 10.2},
                                {57.0, 9.889},
                                {60.0, 9.739},
                                {69.0, 9.132},
                                {81.0, 8.019},
                                {93.0, 6.698},
                                {108.0, 5.786}});
    CHECK(mass.replaces == std::vector<std::string>{"hammer.massLow", "hammer.massHigh"});
    CHECK(gain.replaces.empty());
}

TEST_CASE("each piano is a preset of every string-design and soundboard setting, and applies") {
    const auto presets = settings::describePresets();
    REQUIRE(presets.size() == pianolab::models::pianoDesigns.size());
    CHECK(presets[0].name == "concertGrand");
    CHECK(presets[1].name == "smallerGrand");
    CHECK(presets[2].name == "upright");
    const settings::Settings defaults;
    const auto builtIn = settings::valuesOf(defaults);
    for (const auto& preset : presets) {
        INFO(preset.name);
        CHECK_FALSE(preset.title.empty());
        CHECK_FALSE(preset.about.empty());
        std::vector<std::string> names;
        for (const auto& [name, value] : preset.values) {
            if (!name.starts_with("soundboard.")) {
                names.push_back(name);
            }
        }
        CHECK(names == std::vector<std::string>{"string.coreDiameter", "string.length",
                                                "string.strings", "string.windingDiameter",
                                                "string.woundStrings", "string.youngsModulus"});
        // Every one of the board's settings.
        CHECK(preset.values.size() - names.size() ==
              std::tuple_size_v<decltype(pianolab::models::soundboardConfigFields)>);
        // Every value is valid: the preset applies as a change.
        const auto applied = settings::withChanges(defaults, preset.values);
        REQUIRE(applied.has_value());
        CHECK(settings::valuesOf(*applied).at("string.woundStrings") ==
              preset.values.at("string.woundStrings"));
    }
    // The upright's board is its own.
    CHECK(presets[2].values.at("soundboard.ribs") == settings::Value{11.0});
    // The concert grand is the built-in strings and board.
    for (const auto& [name, value] : presets[0].values) {
        INFO(name);
        CHECK(value == builtIn.at(name));
    }
    // A scale written key by key: the Steinway B's wires in runs of one size keep only their ends.
    const auto& core = std::get<settings::CurvePoints>(presets[1].values.at("string.coreDiameter"));
    CHECK(core.size() < pianolab::engine_core::keyCount);
    CHECK(core.front() == std::vector<double>{21.0, 1.6});
    CHECK(core.back() == std::vector<double>{108.0, 0.775});
}

TEST_CASE("every section is described, in the file's order") {
    const auto sections = settings::describeSections();
    std::vector<std::string> names;
    names.reserve(sections.size());
    for (const auto& section : sections) {
        names.push_back(section.name);
    }
    CHECK(names == std::vector<std::string>{"audio", "midi", "tuning", "string", "hammer",
                                            "soundboard", "touch", "render"});
    CHECK(sections[0].devices);
    CHECK(sections[1].devices);
    CHECK_FALSE(sections[2].devices);
    CHECK(sections[7].notSettable == "sampleRate");
    CHECK(sections[7].notSettableReason.contains("audio.sampleRate"));
    CHECK(sections[0].notSettable.empty());
    // The settings the strings' design (step 4.3), the strike (step 4.4) and the strings' losses
    // (step 5.1) replaced, each with why.
    REQUIRE(sections[3].retired.size() == 7);
    CHECK(sections[3].retired[0].name == "bassInharmonicityA0");
    CHECK(sections[3].retired[0].reason.contains("coreDiameter"));
    CHECK(sections[3].retired[2].name == "attackT60");
    CHECK(sections[3].retired[2].reason.contains("strike"));
    CHECK(sections[3].retired[3].name == "decayT60");
    CHECK(sections[3].retired[6].name == "partialLossT60");
    CHECK(sections[3].retired[6].reason.contains("bridge"));
    REQUIRE(sections[4].retired.size() == 3);
    CHECK(sections[4].retired[0].name == "stiffness");
    CHECK(sections[4].retired[0].reason.contains("feltExponent"));
    CHECK(sections[0].retired.empty());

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
    const auto changed = settings::withChanges({}, {{"string.gain", 20.0},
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
              "string.gain: 20 is outside 0.001-10",
              "render.maxBlock: 0 samples is outside 1-8192 samples",
              "unknown setting 'render.sampleRate'",
              "unknown setting 'string.gian'",
          });
}

TEST_CASE("a curve is changed whole, by its points") {
    const auto changed = settings::withChanges(
        {}, {{"hammer.mass", settings::CurvePoints{{21.0, 12.0}, {60.0, 8.0}, {108.0, 3.0}}}});
    REQUIRE(changed);
    CHECK(changed->piano.hammer.mass ==
          pianolab::engine_core::Curve{{21, 12.0}, {60, 8.0}, {108, 3.0}});
    CHECK(std::get<settings::CurvePoints>(settings::valuesOf(*changed).at("hammer.mass")) ==
          settings::CurvePoints{{21.0, 12.0}, {60.0, 8.0}, {108.0, 3.0}});
}

TEST_CASE("a curve that isn't valid is rejected, saying why") {
    const auto problem = [](const settings::Value& value) {
        const auto changed = settings::withChanges({}, {{"hammer.mass", value}});
        REQUIRE_FALSE(changed);
        REQUIRE(changed.error().size() == 1);
        return changed.error()[0].message;
    };
    CHECK(problem(5.0) ==
          "hammer.mass: expected a curve, a list of [key, value] points, found a number");
    CHECK(problem(std::vector<std::string>{"A"}) ==
          "hammer.mass: expected a curve, a list of [key, value] points, found a list");
    CHECK(problem(std::vector<std::string>{}) == "hammer.mass: a curve needs at least one point");
    CHECK(problem(settings::CurvePoints{}) == "hammer.mass: a curve needs at least one point");
    CHECK(problem(settings::CurvePoints{{21.0}}) ==
          "hammer.mass: point 1 isn't a [key, value] pair");
    CHECK(problem(settings::CurvePoints{{21.0, 3.0}, {30.0, 3.0, 1.0}}) ==
          "hammer.mass: point 2 isn't a [key, value] pair");
    CHECK(problem(settings::CurvePoints{{21.5, 3.0}}) ==
          "hammer.mass: point 1 is at key 21.5, not a whole key");
    CHECK(problem(settings::CurvePoints{{21.0, 3.0}, {1e300, 3.0}}) ==
          "hammer.mass: point 2 is at key 1e+300, off the keyboard (21-108)");
    CHECK(problem(settings::CurvePoints{{std::numeric_limits<double>::quiet_NaN(), 3.0}}) ==
          "hammer.mass: point 1 is at key nan, not a whole key");
    CHECK(problem(settings::CurvePoints{{60.0, 3.0}, {40.0, 3.0}}) ==
          "hammer.mass: point 2 is at key 40, not after point 1's key 60");
    CHECK(problem(settings::CurvePoints{{60.0, 0.25}}) ==
          "hammer.mass: point 1's value 0.25 g is outside 0.5-50 g");
    CHECK(problem(settings::CurvePoints(89, {60.0, 3.0})) == "hammer.mass: more than 88 points");
    CHECK(settings::withChanges({}, {{"midi.inputs", settings::CurvePoints{{21.0, 3.0}}}})
              .error()[0]
              .message == "midi.inputs: expected a list of names, found a curve");
}

TEST_CASE("a count along the keyboard takes whole numbers only") {
    const auto infos = settings::describeSettings();
    const auto strings = std::ranges::find(infos, "string.strings", &settings::SettingInfo::name);
    REQUIRE(strings != infos.end());
    CHECK(strings->integer);
    const auto changed =
        settings::withChanges({}, {{"string.strings", settings::CurvePoints{{21.0, 2.5}}}});
    REQUIRE_FALSE(changed);
    CHECK(changed.error()[0].message ==
          "string.strings: point 1's value 2.5 strings isn't a whole number");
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
