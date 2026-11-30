// Engine-correctness tests for the modal string (step 1.2; first written for the sine key in step
// 0.2, ported from the Rust prototype): timing, clicks, determinism, decay, dampers, silence and
// settings. How it sounds is measured by the
// sound-quality tests in analysis/tests/test_sound.py (step 1.1). Every test renders through the
// real keyboard, built from a validated configuration by the test harness, and also checks that the
// engine had nothing to recover from.

#include "harness.hpp"

#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

using models::testing::sampleRate;
constexpr int a4 = 69;

/// A fresh keyboard of strings from the test configuration, with every partial.
models::PianoKeyboard makeKeyboard() {
    return models::testing::makeTestKeyboard();
}

/// The test configuration with one mode per string: each key a pure sine, for the tests that
/// measure a sine (its zero crossings, its steepest step, its peak).
models::PianoConfig sineConfig() {
    models::PianoConfig config = models::testing::testConfig();
    config.string.detail = 1;
    return config;
}

/// A fresh keyboard of pure sines (see `sineConfig`).
models::PianoKeyboard makeSineKeyboard() {
    return models::testing::makeTestKeyboard(sineConfig());
}

/// The number of samples in `s` seconds at the test sample rate.
std::size_t seconds(double s) {
    return static_cast<std::size_t>(std::lround(s * sampleRate));
}

/// An amplitude in decibels relative to full scale (1.0 = 0 dB).
double decibels(float amplitude) {
    return 20.0 * std::log10(static_cast<double>(amplitude));
}

/// The largest absolute sample value.
float peak(std::span<const float> samples) {
    float result = 0.0F;
    for (const float sample : samples) {
        result = std::max(result, std::abs(sample));
    }
    return result;
}

/// Frequency from the spacing of rising zero crossings, interpolated between samples for
/// sub-sample accuracy.
double measureFrequency(std::span<const float> samples) {
    std::vector<double> crossings;
    for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
        const double a = samples[i];
        const double b = samples[i + 1];
        if (a < 0.0 && b >= 0.0) {
            crossings.push_back(static_cast<double>(i) + a / (a - b));
        }
    }
    REQUIRE(crossings.size() >= 2);
    const auto periods = static_cast<double>(crossings.size() - 1);
    return periods * sampleRate / (crossings.back() - crossings.front());
}

/// The string for MIDI `note`, which must be on the keyboard (A0-C8).
const models::StringKey& stringKey(const models::PianoKeyboard& keyboard, int note) {
    return std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(note - ec::lowestNote)));
}

/// The level a held A4 struck at full velocity rings at after `s` seconds, with `config`.
double heldLevel(const models::StringConfig& config, double s) {
    return config.gain * std::pow(10.0, -3.0 * s / models::decayT60(config, a4));
}

} // namespace

TEST_CASE("a released key falls silent and stops") {
    // How it sounds on the way (pitch, loudness, the release's fall) is checked by the
    // sound-quality tests, in analysis/tests/test_sound.py.
    auto keyboard = makeKeyboard();
    const std::size_t releaseAt = seconds(0.5);
    const std::array events{ec::noteOn(0, a4, 1.0F), ec::noteOff(releaseAt, a4)};
    const auto out = ec::renderOffline(keyboard, events, seconds(1.5));

    CHECK(out.back() == 0.0F);
    CHECK(models::isSilent(stringKey(keyboard, a4)));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("a note starts on its exact sample") {
    // Deliberately not on a block boundary.
    const std::size_t start = 1000;
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(start, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(0.1));

    CHECK(std::ranges::all_of(std::span(out).first(start), [](float s) { return s == 0.0F; }));
    CHECK(out[start + 2] != 0.0F);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("re-striking a ringing key does not click") {
    auto keyboard = makeSineKeyboard();
    const std::size_t restrikeAt = seconds(0.3) + 123; // mid-block, arbitrary phase
    const std::array events{ec::noteOn(0, a4, 0.3F), ec::noteOn(restrikeAt, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(0.6));

    // A smooth sine of amplitude A changes by at most 2*pi*f/SR*A per sample. Allow twice that
    // for the attack glide; a click would be far bigger.
    const double maxAmplitude = models::StringConfig{}.gain;
    const double limit = 2.0 * 2.0 * std::numbers::pi * 440.0 / sampleRate * maxAmplitude;
    double maxStep = 0.0;
    for (std::size_t i = 1; i < out.size(); ++i) {
        maxStep = std::max(maxStep, static_cast<double>(std::abs(out[i] - out[i - 1])));
    }
    CHECK(maxStep < limit);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("rendering is deterministic") {
    const std::array events{ec::noteOn(0, 60, 0.8F), ec::noteOn(500, 64, 0.6F),
                            ec::noteOn(900, 67, 0.7F), ec::noteOff(seconds(0.3), 64)};
    const auto render = [&events] {
        auto keyboard = makeKeyboard();
        return ec::renderOffline(keyboard, events, seconds(0.5));
    };
    CHECK(render() == render());
}

TEST_CASE("the T60 coefficient closes 60 dB in the given time") {
    const double coeff = models::t60Coeff(0.25, sampleRate);
    const double remaining = std::pow(1.0 - coeff, 0.25 * sampleRate);
    CHECK_THAT(remaining, WithinAbs(1e-3, 1e-9));
}

// --- Configuration
// --------------------------------------------------------------------------------

TEST_CASE("the built-in piano configuration is valid") {
    CHECK(models::validate(models::PianoConfig{}).errors.empty());
}

TEST_CASE("piano validation fixes every part and names the setting") {
    models::PianoConfig config;
    config.render.sampleRate = 0.0;
    config.tuning.a4Hz = 1000.0;
    config.string.attackT60 = -0.1;

    const auto result = models::validate(config);

    REQUIRE(result.errors.size() == 3);
    CHECK(result.errors[0].message.starts_with("render.sampleRate: 0 Hz is outside"));
    CHECK(result.errors[1].message.starts_with("tuning.a4Hz: 1000 Hz is outside"));
    CHECK(result.errors[2].message ==
          "string.attackT60: -0.1 s is outside 0.0005-1 s; using the default 0.005 s");
    CHECK(result.config->render.sampleRate == ec::RenderConfig{}.sampleRate);
    CHECK(result.config->tuning.a4Hz == ec::TuningConfig{}.a4Hz);
    CHECK(result.config->string.attackT60 == models::StringConfig{}.attackT60);
}

TEST_CASE("a fixed configuration still makes a working keyboard") {
    models::PianoConfig config = models::testing::testConfig();
    config.render.maxBlock = 0;
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 1);

    auto keyboard = models::makePianoKeyboard(result.config);
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(0.1));

    CHECK(peak(out) > 0.1F);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("the tuning reference changes the pitch") {
    models::PianoConfig config = sineConfig();
    config.tuning.a4Hz = 432.0;
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(1.0));

    CHECK_THAT(measureFrequency(std::span(out).subspan(seconds(0.01))), WithinAbs(432.0, 0.1));
}

TEST_CASE("the string settings change the sound") {
    models::PianoConfig config = sineConfig();
    config.string.gain = 0.5;
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(0.2));

    CHECK_THAT(peak(out), WithinAbs(0.5, 0.01));
}

// --- Live setting changes
// -------------------------------------------------------------------------

namespace {

/// The largest change between neighbouring samples: a click shows up as a big one.
double maxStep(std::span<const float> samples) {
    double result = 0.0;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        result = std::max(result, static_cast<double>(std::abs(samples[i] - samples[i - 1])));
    }
    return result;
}

} // namespace

TEST_CASE("a ringing key takes new settings without a click") {
    auto keyboard = makeSineKeyboard();
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    auto out = ec::renderOffline(keyboard, events, seconds(0.2));

    models::PianoConfig retuned = sineConfig();
    retuned.tuning.a4Hz = 442.0;
    retuned.render.maxBlock = 128;
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(retuned));
    CHECK(keyboard.maxBlock == 128);

    const auto after = ec::renderOffline(keyboard, {}, seconds(0.5));
    out.insert(out.end(), after.begin(), after.end());

    // As in the re-strike test: a smooth sine at full gain changes by at most 2*pi*f/SR*A per
    // sample, and a click would be far bigger.
    const double limit =
        2.0 * 2.0 * std::numbers::pi * 442.0 / sampleRate * models::StringConfig{}.gain;
    CHECK(maxStep(out) < limit);
    CHECK_THAT(measureFrequency(after), WithinAbs(442.0, 0.1));
    // It keeps ringing where it was: the loudest point is right after the change.
    CHECK_THAT(peak(after), WithinRel(heldLevel(models::StringConfig{}, 0.2), 0.02));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("a fading key takes the new release time") {
    const auto fadeWith = [](double releaseT60) {
        auto keyboard = makeKeyboard();
        const std::array events{ec::noteOn(0, a4, 1.0F), ec::noteOff(seconds(0.1), a4)};
        static_cast<void>(ec::renderOffline(keyboard, events, seconds(0.15)));
        models::PianoConfig config = models::testing::testConfig();
        config.string.releaseT60 = releaseT60;
        ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(config));
        const auto later = ec::renderOffline(keyboard, {}, seconds(0.5));
        return peak(std::span(later).last(seconds(0.05)));
    };
    // At the change the key has faded to about 0.06. With the built-in 0.25 s it is silent half
    // a second later; with 10 s it fades at the string's own pace instead (A4's held T60, about
    // 4.6 s), so half a second later it's still about half as loud.
    CHECK(fadeWith(models::StringConfig{}.releaseT60) < 1e-3F);
    CHECK(fadeWith(10.0) > 0.02F);
}

TEST_CASE("a gain change is heard from the next strike") {
    auto keyboard = makeSineKeyboard();
    const std::array first{ec::noteOn(0, a4, 1.0F)};
    static_cast<void>(ec::renderOffline(keyboard, first, seconds(0.1)));

    models::PianoConfig louder = sineConfig();
    louder.string.gain = 0.5;
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(louder));
    const auto ringing = ec::renderOffline(keyboard, {}, seconds(0.1));
    CHECK_THAT(peak(ringing), WithinRel(heldLevel(models::StringConfig{}, 0.1), 0.02));

    const std::array again{ec::noteOn(0, a4, 1.0F)};
    const auto struck = ec::renderOffline(keyboard, again, seconds(0.2));
    CHECK_THAT(peak(std::span(struck).last(seconds(0.05))),
               WithinRel(heldLevel(louder.string, 0.15), 0.02));
}

// --- Decay and dampers
// --------------------------------------------------------------------------------

TEST_CASE("a held note's decay time follows the keyboard") {
    const models::StringConfig config;
    CHECK_THAT(models::decayT60(config, ec::lowestNote), WithinRel(config.decayT60Low, 1e-12));
    CHECK_THAT(models::decayT60(config, ec::highestNote), WithinRel(config.decayT60High, 1e-12));
    // Evenly spread on a log scale: halfway along, the geometric mean.
    const double middle = std::sqrt(config.decayT60Low * config.decayT60High);
    const double halfway = (ec::lowestNote + ec::highestNote) / 2.0;
    CHECK(models::decayT60(config, static_cast<int>(std::floor(halfway))) > middle);
    CHECK(models::decayT60(config, static_cast<int>(std::ceil(halfway))) < middle);
}

TEST_CASE("a held note dies away by itself at its decay rate") {
    auto keyboard = makeSineKeyboard();
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(2.0));
    const auto at = [&out](double s) {
        return static_cast<double>(peak(std::span(out).subspan(seconds(s), seconds(0.01))));
    };
    const models::StringConfig config;
    CHECK_THAT(at(1.0), WithinRel(heldLevel(config, 1.0), 0.01));
    CHECK_THAT(at(1.9) / at(0.9),
               WithinRel(std::pow(10.0, -3.0 / models::decayT60(config, a4)), 0.01));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("keys above the highest damper ring on when released") {
    const auto render = [](int note, bool releaseIt) {
        auto keyboard = makeKeyboard();
        std::vector events{ec::noteOn(0, note, 1.0F)};
        if (releaseIt) {
            events.push_back(ec::noteOff(seconds(0.1), note));
        }
        return ec::renderOffline(keyboard, events, seconds(0.5));
    };
    const int lastDamped = static_cast<int>(models::StringConfig{}.highestDamper);
    // Undamped: releasing changes nothing at all.
    CHECK(render(lastDamped + 1, true) == render(lastDamped + 1, false));
    CHECK(render(ec::highestNote, true) == render(ec::highestNote, false));
    // Damped: the damper cuts it short.
    const auto damped = render(lastDamped, true);
    const auto held = render(lastDamped, false);
    CHECK(peak(std::span(damped).last(seconds(0.1))) <
          peak(std::span(held).last(seconds(0.1))) * 0.01F);
}

TEST_CASE("an undamped key still falls silent and stops once released") {
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F),
                            ec::noteOff(seconds(0.1), ec::highestNote)};
    // C8 rings out over its own T60 (1 s): below -100 dB after about 1.7 s.
    const auto out = ec::renderOffline(keyboard, events, seconds(2.5));
    CHECK(out.back() == 0.0F);
    CHECK(models::isSilent(stringKey(keyboard, ec::highestNote)));
}

TEST_CASE("a held key that has died away falls silent and stops") {
    // Without this a held string's level would decay on into denormals, which are slow.
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(2.5));
    CHECK(out.back() == 0.0F);
    const auto& key = stringKey(keyboard, ec::highestNote);
    CHECK_FALSE(key.state.released);
    CHECK(models::isSilent(key));
    CHECK(key.state.level == 0.0);
}

TEST_CASE("every key can have a damper, from the settings") {
    models::PianoConfig config = models::testing::testConfig();
    config.string.highestDamper = static_cast<std::size_t>(ec::highestNote);
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F),
                            ec::noteOff(seconds(0.1), ec::highestNote)};
    const auto out = ec::renderOffline(keyboard, events, seconds(0.5));
    // The damper's 0.25 s T60, not C8's own 1 s: well under -60 dB 0.35 s after release.
    CHECK(decibels(peak(std::span(out).last(seconds(0.05)))) < -60.0);
}

TEST_CASE("detail and the highest damper are checked") {
    models::PianoConfig config = models::testing::testConfig();
    config.string.detail = models::maxModes + 1;
    config.string.highestDamper = 109;
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 2);
    CHECK(result.errors[0].message.starts_with("string.highestDamper: 109 is outside 21-108"));
    CHECK(result.errors[1].message.starts_with("string.detail: 65 modes is outside 1-64 modes"));
    CHECK(result.config->string.detail == models::StringConfig{}.detail);
}

// --- Partials
// --------------------------------------------------------------------------------

TEST_CASE("a string has its partials up to the detail, all below the Nyquist frequency") {
    // C8 (4186 Hz) at 48 kHz: 5 partials fit below 24 kHz.
    CHECK(models::partialCount(64, 4186.0, sampleRate) == 5);
    // A partial exactly at the Nyquist frequency is left out too.
    CHECK(models::partialCount(64, 1000.0, sampleRate) == 23);
    CHECK(models::partialCount(10, 1000.0, sampleRate) == 10);
    // A fundamental above the Nyquist frequency can't sound at all.
    CHECK(models::partialCount(64, 5000.0, 8'000.0) == 0);

    const auto keyboard = makeKeyboard();
    CHECK(stringKey(keyboard, ec::lowestNote).coeffs.modeCount == models::maxModes);
    CHECK(stringKey(keyboard, ec::highestNote).coeffs.modeCount == 5);
    CHECK(stringKey(keyboard, ec::highestNote).coeffs.renderedModes == 8);
}

TEST_CASE("the partials are harmonic, and as loud as the hammer starts them") {
    const auto keyboard = makeKeyboard();
    const auto& key = stringKey(keyboard, a4);
    const models::HammerConfig hammer;
    const double position = models::strikePosition(hammer, a4);
    const double contact = models::contactTime(hammer, a4);
    const double fundamental = models::partialStrength(position, contact, 1, 440.0);
    // A4 has the partials below 24 kHz: 54 of them.
    REQUIRE(key.coeffs.modeCount == 54);
    for (std::size_t n = 0; n < key.coeffs.modeCount; ++n) {
        const int number = static_cast<int>(n) + 1;
        const auto& mode = key.coeffs.modes.at(n);
        INFO("partial " << number);
        // Turning by `number` times the fundamental's step, to single precision.
        CHECK_THAT(std::atan2(mode.sinStep, mode.cosStep),
                   WithinAbs(std::remainder(2.0 * std::numbers::pi * 440.0 * number / sampleRate,
                                            2.0 * std::numbers::pi),
                             1e-6));
        // In the same proportion to the fundamental as the hammer starts them.
        const double expected = models::partialStrength(position, contact, number, 440.0 * number);
        CHECK_THAT(mode.weight / key.coeffs.modes[0].weight,
                   WithinAbs(expected / fundamental, 1e-6));
    }
}

TEST_CASE("a struck string peaks at its gain, whatever its detail") {
    for (const int note : {ec::lowestNote, a4, ec::highestNote}) {
        for (const std::size_t detail : {std::size_t{1}, std::size_t{8}, models::maxModes}) {
            models::PianoConfig config = models::testing::testConfig();
            config.string.detail = detail;
            // A slow decay, so the level hardly changes over the stretch measured.
            config.string.decayT60Low = 120.0;
            config.string.decayT60High = 120.0;
            auto keyboard = models::testing::makeTestKeyboard(config);
            const std::array events{ec::noteOn(0, note, 1.0F)};
            const auto out = ec::renderOffline(keyboard, events, seconds(0.2));
            INFO("note " << note << ", detail " << detail);
            CHECK_THAT(peak(std::span(out).last(seconds(0.1))),
                       WithinRel(config.string.gain, 0.03));
        }
    }
}

TEST_CASE("a detail of 1 is a pure sine at the fundamental") {
    auto keyboard = makeSineKeyboard();
    REQUIRE(stringKey(keyboard, a4).coeffs.modeCount == 1);
    CHECK(stringKey(keyboard, a4).coeffs.modes[0].weight == 1.0);
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = ec::renderOffline(keyboard, events, seconds(1.0));
    CHECK_THAT(measureFrequency(std::span(out).subspan(seconds(0.01))), WithinAbs(440.0, 0.01));
}

TEST_CASE("hammer and detail changes are heard from the next strike") {
    // A2 struck with 16 partials, then given new hammers and a single partial while it rings.
    models::PianoConfig rich = models::testing::testConfig();
    rich.string.detail = 16;
    models::PianoConfig changed = sineConfig();
    changed.hammer.stiffnessLow *= 4.0;
    const std::array events{ec::noteOn(0, 45, 1.0F)};

    auto kept = models::testing::makeTestKeyboard(rich);
    auto adopting = models::testing::makeTestKeyboard(rich);
    static_cast<void>(ec::renderOffline(kept, events, seconds(0.1)));
    static_cast<void>(ec::renderOffline(adopting, events, seconds(0.1)));
    ec::adoptSettings(adopting, models::testing::makeTestKeyboard(changed));

    // Until it's struck again it rings exactly as before: no partial jumps or drops out.
    const auto ringing = ec::renderOffline(adopting, {}, seconds(0.1));
    CHECK(ringing == ec::renderOffline(kept, {}, seconds(0.1)));

    // Struck again, it has the new settings: one partial.
    const std::array again{ec::noteOn(0, 45, 1.0F)};
    static_cast<void>(ec::renderOffline(adopting, again, seconds(0.01)));
    CHECK(stringKey(adopting, 45).state.soundingModes == models::modeLanes);
    CHECK(stringKey(adopting, 45).state.modes[1].weight == 0.0F);
    CHECK(adopting.diagnostics.total == 0);
}

TEST_CASE("a partial that starts sounding at a strike starts from zero") {
    // Struck with one partial, the others don't sound; given every partial and struck again,
    // they start at the beginning of their waveform rather than wherever they were left.
    auto keyboard = makeSineKeyboard();
    const std::array events{ec::noteOn(0, 45, 1.0F)};
    static_cast<void>(ec::renderOffline(keyboard, events, seconds(0.1)));
    ec::adoptSettings(keyboard, makeKeyboard());
    const std::size_t a2 = 45 - ec::lowestNote;
    keyboard.keys[a2] = models::strike(keyboard.keys[a2], 1.0F);
    const auto& key = stringKey(keyboard, 45);
    REQUIRE(key.state.soundingModes == models::maxModes);
    for (std::size_t n = models::modeLanes; n < models::maxModes; ++n) {
        CHECK(key.state.modes.at(n).sin == 0.0F);
        CHECK(key.state.modes.at(n).cos == 1.0F);
    }
    CHECK(key.state.modes[0].sin != 0.0F); // the fundamental rings on
}

TEST_CASE("the sound doesn't depend on how it's cut into blocks") {
    const auto render = [](std::size_t maxBlock) {
        models::PianoConfig config = models::testing::testConfig();
        config.render.maxBlock = maxBlock;
        auto keyboard = models::testing::makeTestKeyboard(config);
        const std::array events{ec::noteOn(0, 33, 1.0F), ec::noteOn(1001, a4, 0.7F),
                                ec::noteOff(seconds(0.3), 33)};
        return ec::renderOffline(keyboard, events, seconds(0.5));
    };
    CHECK(render(256) == render(37));
}
