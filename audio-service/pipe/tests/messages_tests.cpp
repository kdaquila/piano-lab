// The service pipe's messages: every command reads as it should, anything else becomes the
// right JSON-RPC error (never a crash), and replies and events are written as JSON-RPC 2.0.

#include <pianolab/pipe/messages.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace pipe = pianolab::pipe;

namespace {

/// Reads `line`, failing the test if it isn't a valid request.
pipe::Request read(const std::string& line) {
    const auto request = pipe::readRequest(line);
    INFO(line);
    REQUIRE(request.has_value());
    return *request;
}

/// Reads `line`, failing the test if it is a valid request.
pipe::RpcError rejected(const std::string& line) {
    const auto request = pipe::readRequest(line);
    INFO(line);
    REQUIRE_FALSE(request.has_value());
    return request.error();
}

} // namespace

TEST_CASE("note commands read as notifications, with their parameters") {
    const auto on =
        read(R"({"jsonrpc":"2.0","method":"note.on","params":{"key":60,"velocity":0.8}})");
    CHECK_FALSE(on.id.has_value());
    const auto* noteOn = std::get_if<pipe::NoteOn>(&on.command);
    REQUIRE(noteOn != nullptr);
    CHECK(noteOn->key == 60);
    CHECK(noteOn->velocity == 0.8);

    const auto off = read(R"({"jsonrpc":"2.0","method":"note.off","params":{"key":60}})");
    REQUIRE(std::holds_alternative<pipe::NoteOff>(off.command));
    CHECK(std::get<pipe::NoteOff>(off.command).key == 60);
    const auto pedal = read(R"({"jsonrpc":"2.0","method":"pedal","params":{"down":true}})");
    REQUIRE(std::holds_alternative<pipe::SustainPedal>(pedal.command));
    CHECK(std::get<pipe::SustainPedal>(pedal.command).down);
}

TEST_CASE("requests keep their id, and methods without parameters need none") {
    const auto status = read(R"({"jsonrpc":"2.0","id":7,"method":"status"})");
    CHECK(status.id == 7);
    CHECK(std::holds_alternative<pipe::GetStatus>(status.command));

    CHECK(std::holds_alternative<pipe::ListDevices>(
        read(R"({"jsonrpc":"2.0","id":3,"method":"devices.list"})").command));
    CHECK(std::holds_alternative<pipe::StartRecording>(
        read(R"({"jsonrpc":"2.0","id":4,"method":"recording.start"})").command));
    CHECK(std::holds_alternative<pipe::StopRecording>(
        read(R"({"jsonrpc":"2.0","id":5,"method":"recording.stop"})").command));
}

TEST_CASE("settings.set reads numbers, texts and lists of texts by name") {
    const auto request =
        read(R"({"jsonrpc":"2.0","id":9,"method":"settings.set","params":)"
             R"({"string.gain":0.5,"audio.type":"ASIO","midi.inputs":["Digital Piano","Pads"]}})");
    const auto* set = std::get_if<pipe::SetSettings>(&request.command);
    REQUIRE(set != nullptr);
    REQUIRE(set->values.size() == 3);
    CHECK(std::get<double>(set->values.at("string.gain")) == 0.5);
    CHECK(std::get<std::string>(set->values.at("audio.type")) == "ASIO");
    CHECK(std::get<std::vector<std::string>>(set->values.at("midi.inputs")) ==
          std::vector<std::string>{"Digital Piano", "Pads"});
}

TEST_CASE("settings.set reads a curve as [key, value] points, apart from lists of texts") {
    const auto request =
        read(R"({"jsonrpc":"2.0","id":9,"method":"settings.set","params":)"
             R"({"hammer.mass":[[21,11],[108,3.5]],"midi.inputs":[],"audio.type":"A"}})");
    const auto* set = std::get_if<pipe::SetSettings>(&request.command);
    REQUIRE(set != nullptr);
    CHECK(std::get<std::vector<std::vector<double>>>(set->values.at("hammer.mass")) ==
          std::vector<std::vector<double>>{{21.0, 11.0}, {108.0, 3.5}});
    // An empty list could be either: it reads as a list of texts, and a curve's setting says it
    // has no points.
    CHECK(std::get<std::vector<std::string>>(set->values.at("midi.inputs")).empty());

    // Points must be lists of numbers (that each is a pair is the settings' check).
    for (const std::string bad : {R"([[21,"a"]])", R"([[21,1],"a"])", R"([[21,[1]]])"}) {
        const auto error = rejected(
            R"({"jsonrpc":"2.0","id":9,"method":"settings.set","params":{"x":)" + bad + "}}");
        CHECK(error.code == pipe::error_code::invalidParams);
    }
}

TEST_CASE("settings.init reads the settings to start with, and none is the built-ins") {
    const auto request =
        read(R"({"jsonrpc":"2.0","id":1,"method":"settings.init","params":{"tuning.a4Hz":442}})");
    const auto* init = std::get_if<pipe::InitSettings>(&request.command);
    REQUIRE(init != nullptr);
    CHECK(std::get<double>(init->values.at("tuning.a4Hz")) == 442.0);

    const auto none = read(R"({"jsonrpc":"2.0","id":2,"method":"settings.init"})");
    REQUIRE(std::holds_alternative<pipe::InitSettings>(none.command));
    CHECK(std::get<pipe::InitSettings>(none.command).values.empty());
}

TEST_CASE("the settings for a render are read, all three parts required") {
    const auto settings = pipe::readRenderSettings(
        R"({"source":"D:/piano-lab/settings.toml","values":{"string.gain":0.5},)"
        R"("warnings":["settings.toml:2: unknown setting 'string.gian'; ignored"]})"
        "\n");
    REQUIRE(settings);
    CHECK(settings->source == "D:/piano-lab/settings.toml");
    CHECK(std::get<double>(settings->values.at("string.gain")) == 0.5);
    CHECK(settings->warnings ==
          std::vector<std::string>{"settings.toml:2: unknown setting 'string.gian'; ignored"});

    CHECK_FALSE(pipe::readRenderSettings(R"({"source":"","values":{}})"));
    CHECK_FALSE(pipe::readRenderSettings(R"({"source":"","values":{},"warnings":[],"x":1})"));
    CHECK_FALSE(pipe::readRenderSettings("not json"));
}

TEST_CASE("text that isn't JSON is a parse error") {
    for (const std::string& line : {std::string("not json"), std::string("{"), std::string(""),
                                    std::string("\xff\xfe\x00garbage", 10)}) {
        CHECK(rejected(line).code == pipe::error_code::parseError);
    }
}

TEST_CASE("JSON that isn't a JSON-RPC 2.0 request is an invalid request") {
    CHECK(rejected(R"([1,2,3])").code == pipe::error_code::invalidRequest);
    CHECK(rejected(R"({"jsonrpc":"2.0"})").code == pipe::error_code::invalidRequest);
    CHECK(rejected(R"({"method":"status"})").code == pipe::error_code::invalidRequest);
    CHECK(rejected(R"({"jsonrpc":"2.0","method":"status","extra":1})").code ==
          pipe::error_code::invalidRequest);

    const auto oldVersion = rejected(R"({"jsonrpc":"1.0","id":3,"method":"status"})");
    CHECK(oldVersion.code == pipe::error_code::invalidRequest);
    CHECK(oldVersion.id == 3);

    // We only ever send whole-number ids, so anything else is a mistake.
    const auto textId = rejected(R"({"jsonrpc":"2.0","id":"a","method":"status"})");
    CHECK(textId.code == pipe::error_code::invalidRequest);
    CHECK_FALSE(textId.id.has_value());
}

TEST_CASE("errors keep the request's id when it can be read") {
    const auto unknown = rejected(R"({"jsonrpc":"2.0","id":12,"method":"self.destruct"})");
    CHECK(unknown.code == pipe::error_code::methodNotFound);
    CHECK(unknown.id == 12);
    CHECK(unknown.message.contains("self.destruct"));

    const auto broken = rejected(R"({"jsonrpc":"2.0","id":13,"method":"status","x":)");
    CHECK(broken.id == 13);
}

TEST_CASE("wrong parameters are invalid params") {
    const std::array lines{
        R"({"jsonrpc":"2.0","method":"note.on"})",                     // none
        R"({"jsonrpc":"2.0","method":"note.on","params":{"key":60}})", // one missing
        R"({"jsonrpc":"2.0","method":"note.on","params":{"key":"sixty","velocity":1}})",
        R"({"jsonrpc":"2.0","method":"note.off","params":{"key":60,"extra":true}})",
        R"({"jsonrpc":"2.0","id":4,"method":"status","params":{"verbose":true}})",
        R"({"jsonrpc":"2.0","id":5,"method":"settings.set","params":{"string.gain":true}})",
        R"({"jsonrpc":"2.0","id":6,"method":"settings.set","params":[0.5]})",
    };
    for (const char* line : lines) {
        CHECK(rejected(line).code == pipe::error_code::invalidParams);
    }
}

TEST_CASE("anything after the message is rejected") {
    CHECK_FALSE(pipe::readRequest(R"({"jsonrpc":"2.0","method":"status"} trailing)").has_value());
    CHECK_FALSE(
        pipe::readRequest(R"({"jsonrpc":"2.0","method":"status"}{"jsonrpc":"2.0"})").has_value());
}

TEST_CASE("over-long lines are rejected without being read") {
    const std::string line = R"({"jsonrpc":"2.0","method":"status","pad":")" +
                             std::string(pipe::maxLineBytes, 'x') + R"("})";
    CHECK(rejected(line).message == "line too long");
}

TEST_CASE("replies are JSON-RPC 2.0 results and errors") {
    CHECK(pipe::resultLine(7, std::monostate{}) == R"({"jsonrpc":"2.0","id":7,"result":null})");
    CHECK(pipe::resultLine(8, pipe::SettingValues{{"string.gain", 0.5}}) ==
          R"({"jsonrpc":"2.0","id":8,"result":{"string.gain":0.5}})");
    CHECK(pipe::resultLine(9, pipe::RecordingStopped{.file = "take.wav", .seconds = 2.5}) ==
          R"({"jsonrpc":"2.0","id":9,"result":{"file":"take.wav","seconds":2.5}})");

    CHECK(pipe::errorLine({.id = 3, .code = pipe::error_code::failed, .message = "nope"}) ==
          R"({"jsonrpc":"2.0","id":3,"error":{"code":-32000,"message":"nope"}})");
    CHECK(pipe::errorLine({.id = {}, .code = pipe::error_code::parseError, .message = "bad"}) ==
          R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"bad"}})");
}

TEST_CASE("the settings schema leaves out what a setting doesn't have") {
    pipe::SettingsSchema schema;
    schema.settings = {
        {.name = "string.gain",
         .kind = "number",
         .min = 0.0,
         .max = 1.0,
         .unit = "",
         .description = "Peak amplitude",
         .defaultValue = 0.25,
         .integer = false,
         .restartsDevices = false,
         .startupOnly = false,
         .replaces = std::nullopt},
        {.name = "audio.output",
         .kind = "text",
         .min = {},
         .max = {},
         .unit = "",
         .description = "Output device",
         .defaultValue = std::string(),
         .integer = false,
         .restartsDevices = true,
         .startupOnly = false,
         .replaces = std::nullopt},
    };
    CHECK(pipe::schemaText(schema) ==
          R"({"sections":[],"settings":[)"
          R"({"name":"string.gain","kind":"number","min":0,"max":1,"unit":"",)"
          R"("description":"Peak amplitude","defaultValue":0.25,"integer":false,)"
          R"("restartsDevices":false,"startupOnly":false},)"
          R"({"name":"audio.output","kind":"text","unit":"","description":"Output device",)"
          R"("defaultValue":"","integer":false,"restartsDevices":true,"startupOnly":false}],)"
          R"("presets":[]})");
}

TEST_CASE("the schema for the settings layer has the sections and the settings") {
    const pipe::SettingsSchema schema{
        .sections = {{.name = "render",
                      .about = "How the engine renders",
                      .devices = false,
                      .notSettable = "sampleRate",
                      .notSettableReason = "the device decides it",
                      .retired = {{.name = "oldBlock", .reason = "blocks are sized another way"}}}},
        .settings = {{.name = "render.maxBlock",
                      .kind = "number",
                      .min = 1.0,
                      .max = 8192.0,
                      .unit = "samples",
                      .description = "Longest block",
                      .defaultValue = 512.0,
                      .integer = true,
                      .restartsDevices = false,
                      .startupOnly = false,
                      .replaces = std::nullopt}},
        .presets = {{.name = "short",
                     .title = "Short blocks",
                     .about = "For low latency",
                     .values = {{"render.maxBlock", 64.0}}}},
    };
    CHECK(pipe::schemaText(schema) ==
          R"({"sections":[{"name":"render","about":"How the engine renders","devices":false,)"
          R"("notSettable":"sampleRate","notSettableReason":"the device decides it",)"
          R"("retired":[{"name":"oldBlock","reason":"blocks are sized another way"}]}],)"
          R"("settings":[{"name":"render.maxBlock","kind":"number","min":1,"max":8192,)"
          R"("unit":"samples","description":"Longest block","defaultValue":512,"integer":true,)"
          R"("restartsDevices":false,"startupOnly":false}],"presets":[{"name":"short",)"
          R"("title":"Short blocks","about":"For low latency","values":{"render.maxBlock":64}}]})");
}

TEST_CASE("events are JSON-RPC 2.0 notifications named after the event") {
    CHECK(
        pipe::eventLine(pipe::Ready{.version = "0.1.0", .maxLineBytes = 1048576}) ==
        R"({"jsonrpc":"2.0","method":"ready","params":{"version":"0.1.0","maxLineBytes":1048576}})");
    CHECK(pipe::eventLine(pipe::LogLine{.level = "warning", .message = R"(say "hi")"}) ==
          R"({"jsonrpc":"2.0","method":"log",)"
          R"("params":{"level":"warning","message":"say \"hi\"","problem":false}})");
    CHECK(pipe::eventLine(pipe::LogLine{.level = "warning", .message = "gone", .problem = true}) ==
          R"({"jsonrpc":"2.0","method":"log",)"
          R"("params":{"level":"warning","message":"gone","problem":true}})");
    CHECK(pipe::eventLine(pipe::ActiveKeys{.keys = {60, 64, 67}}) ==
          R"({"jsonrpc":"2.0","method":"keys","params":{"keys":[60,64,67]}})");
    CHECK(pipe::eventLine(pipe::NotesPlayed{.notes = {{.key = 60, .velocity = 0.5}}}) ==
          R"({"jsonrpc":"2.0","method":"played","params":{"notes":[{"key":60,"velocity":0.5}]}})");
    CHECK(pipe::eventLine(pipe::PedalState{.down = true}) ==
          R"({"jsonrpc":"2.0","method":"pedal","params":{"down":true}})");
    CHECK(pipe::eventLine(pipe::Level{.peak = 0.25}) ==
          R"({"jsonrpc":"2.0","method":"level","params":{"peak":0.25}})");
    CHECK(pipe::eventLine(pipe::Load{.peak = 0.5, .average = 0.25}) ==
          R"({"jsonrpc":"2.0","method":"load","params":{"peak":0.5,"average":0.25}})");
    CHECK(pipe::eventLine(pipe::SettingsChanged{
              .values = {{"midi.inputs", std::vector<std::string>{"Pads"}}}}) ==
          R"({"jsonrpc":"2.0","method":"settings","params":{"values":{"midi.inputs":["Pads"]}}})");
    CHECK(pipe::eventLine(pipe::Devices{.audio = {{.type = "ASIO", .outputs = {"Focusrite"}}},
                                        .midi = {"Pads"}}) ==
          R"({"jsonrpc":"2.0","method":"devices",)"
          R"("params":{"audio":[{"type":"ASIO","outputs":["Focusrite"]}],"midi":["Pads"]}})");
    CHECK(
        pipe::eventLine(pipe::Problems{.problems = {{.level = "warning", .message = "no MIDI"}}}) ==
        R"({"jsonrpc":"2.0","method":"problems",)"
        R"("params":{"problems":[{"level":"warning","message":"no MIDI"}]}})");
    CHECK(pipe::eventLine(pipe::Problems{}) ==
          R"({"jsonrpc":"2.0","method":"problems","params":{"problems":[]}})");
}

TEST_CASE("a written event or reply is one line") {
    const auto line = pipe::eventLine(pipe::LogLine{.level = "info", .message = "two\nlines"});
    CHECK_FALSE(line.contains('\n'));
}
