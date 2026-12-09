// Engine-correctness tests for the modal string (step 1.2; first written for the sine key in step
// 0.2, ported from the Rust prototype): timing, clicks, determinism, decay, dampers, silence and
// settings. How it sounds is measured by the
// sound-quality tests in analysis/tests/test_sound.py (step 1.1). Every test renders through the
// real keyboard, built from a validated configuration by the test harness, and also checks that the
// engine had nothing to recover from.

#include "harness.hpp"

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/diagnostics.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/board_sound.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;

/// Each key's bridge point on the built-in board.
const models::KeyBridge& bridgeOf(int note) {
    static const models::KeyBridges bridges = pianolab::testing::builtInBridges();
    return bridges.at(static_cast<std::size_t>(note - pianolab::engine_core::lowestNote));
}

/// `models::decayRate` on the built-in board.
double decayOnBoard(const models::StringConfig& config, int note, double pitch, int number) {
    return models::decayRate(config, note, pitch, number, bridgeOf(note));
}

/// `models::unison` on the built-in board.
models::Unison unisonOnBoard(const models::StringConfig& config, int note, double pitch,
                             int number) {
    return models::unison(config, note, pitch, number, bridgeOf(note));
}

/// Partial `number` of MIDI `note`'s one string on the built-in board, the key tuned so it sounds
/// at `pitch` hertz (`models::tunedOnBoard`): as the keyboard has it.
models::UnisonMode partialOnBoard(const models::StringConfig& config, int note, double pitch,
                                  int number) {
    const double tuned = models::tunedOnBoard(config, note, pitch, bridgeOf(note));
    return unisonOnBoard(config, note, tuned, number).modes[0];
}
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

using models::testing::sampleRate;
constexpr int a4 = 69;

/// A fresh keyboard of strings from the test configuration, with every partial.
models::StringKeyboard makeKeyboard() {
    return models::testing::makeTestKeyboard();
}

/// A velocity soft enough that the stretch's glide (step 5.3) is far below what the pitch tests
/// measure, a sine's pitch moving by under a millionth, yet loud enough to ring through the
/// measurement: a piano, whose strings swing too little to stretch.
constexpr float softly = 1.0F / 127.0F;

/// The test configuration with one mode per string: each key a pure sine, for the tests that
/// measure a sine (its zero crossings, its steepest step, its peak).
models::PianoConfig sineConfig() {
    models::PianoConfig config = models::testing::testConfig();
    config.string.detail = 1;
    return config;
}

/// A fresh keyboard of pure sines (see `sineConfig`).
models::StringKeyboard makeSineKeyboard() {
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

/// The amplitude of `samples` at `frequency` hertz, through a Hann window: exact for a steady sine
/// whose neighbours are several of the window's bins away.
double amplitudeAt(std::span<const float> samples, double frequency) {
    double re = 0.0;
    double im = 0.0;
    double sum = 0.0;
    const auto count = static_cast<double>(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double w =
            0.5 - (0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / count));
        const double phase =
            2.0 * std::numbers::pi * frequency * static_cast<double>(i) / sampleRate;
        re += w * static_cast<double>(samples[i]) * std::cos(phase);
        im -= w * static_cast<double>(samples[i]) * std::sin(phase);
        sum += w;
    }
    return 2.0 * std::hypot(re, im) / sum;
}

/// The string for MIDI `note`, which must be on the keyboard (A0-C8).
const models::StringKey& stringKey(const models::StringKeyboard& keyboard, int note) {
    return std::get<models::StringKey>(
        keyboard.keys.at(static_cast<std::size_t>(note - ec::lowestNote)));
}

/// The level a held A4 of pure sines (`sineConfig`) struck at full velocity rings at after `s`
/// seconds, decaying as `config` says.
double heldLevel(const models::StringConfig& config, double s) {
    return models::testing::struckPeak(sineConfig(), a4) *
           std::exp(-decayOnBoard(config, a4, 440.0, 1) * s);
}

} // namespace

TEST_CASE("a released key falls silent and stops") {
    // How it sounds on the way (pitch, loudness, the release's fall) is checked by the
    // sound-quality tests, in analysis/tests/test_sound.py.
    auto keyboard = makeKeyboard();
    const std::size_t releaseAt = seconds(0.5);
    const std::array events{ec::noteOn(0, a4, 1.0F), ec::noteOff(releaseAt, a4)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(1.5));

    CHECK(out.back() == 0.0F);
    CHECK(models::isSilent(stringKey(keyboard, a4)));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("a note starts on its exact sample") {
    // Deliberately not on a block boundary.
    const std::size_t start = 1000;
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(start, a4, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(0.1));

    CHECK(std::ranges::all_of(std::span(out).first(start), [](float s) { return s == 0.0F; }));
    CHECK(out[start + 2] != 0.0F);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("re-striking a ringing key does not click") {
    auto keyboard = makeSineKeyboard();
    const std::size_t restrikeAt = seconds(0.3) + 123; // mid-block, arbitrary phase
    const std::array events{ec::noteOn(0, a4, 0.3F), ec::noteOn(restrikeAt, a4, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(0.6));

    // A smooth sine of amplitude A changes by at most 2*pi*f/SR*A per sample. Allow twice that
    // for the attack glide; a click would be far bigger.
    const double maxAmplitude = models::testing::struckPeak(sineConfig(), a4);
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
        return models::testing::renderBridge(keyboard, events, seconds(0.5));
    };
    CHECK(render() == render());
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
    config.string.releaseT60 = -0.1;

    const auto result = models::validate(config);

    REQUIRE(result.errors.size() == 3);
    CHECK(result.errors[0].message.starts_with("render.sampleRate: 0 Hz is outside"));
    CHECK(result.errors[1].message.starts_with("tuning.a4Hz: 1000 Hz is outside"));
    CHECK(result.errors[2].message ==
          "string.releaseT60: -0.1 s is outside 0.01-30 s; using the default 0.25 s");
    CHECK(result.config->render.sampleRate == ec::RenderConfig{}.sampleRate);
    CHECK(result.config->tuning.a4Hz == ec::TuningConfig{}.a4Hz);
    CHECK(result.config->string.releaseT60 == models::StringConfig{}.releaseT60);
}

TEST_CASE("a fixed configuration still makes a working keyboard") {
    models::PianoConfig config = models::testing::testConfig();
    config.render.maxBlock = 0;
    const auto result = models::validate(config);
    REQUIRE(result.errors.size() == 1);

    auto keyboard = models::makeStringKeyboard(result.config, &pianolab::testing::builtInBoard());
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(0.1));

    CHECK(peak(out) > 0.1F);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("the tuning reference changes the pitch") {
    models::PianoConfig config = sineConfig();
    config.tuning.a4Hz = 432.0;
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, a4, softly)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(1.0));

    CHECK_THAT(measureFrequency(std::span(out).subspan(seconds(0.01))), WithinAbs(432.0, 0.1));
}

TEST_CASE("the gain is the whole piano's level") {
    // How loud each key is against the others is the physics'; the gain only sets where it all
    // sits, so doubling it doubles every sample.
    const auto play = [](double gain) {
        models::PianoConfig config = models::testing::testConfig();
        config.string.gain = gain;
        auto piano = models::testing::makeTestPiano(config);
        const std::array events{ec::noteOn(0, 36, 1.0F), ec::noteOn(0, a4, 0.7F),
                                ec::noteOn(0, 100, 1.0F)};
        return ec::renderOffline(piano, events, seconds(0.2));
    };
    const auto quiet = play(0.25);
    const auto loud = play(0.5);
    REQUIRE(peak(quiet.left) > 0.01F);
    float apart = 0.0F;
    for (std::size_t i = 0; i < quiet.size(); ++i) {
        apart = std::max({apart, std::abs(loud.left[i] - (2.0F * quiet.left[i])),
                          std::abs(loud.right[i] - (2.0F * quiet.right[i]))});
    }
    // Not to the bit: a key's silence is measured against the level, so its faintest modes stop at
    // a slightly different moment (with 8.1's hammers, 5e-5 of the peak).
    CHECK(apart < 1e-4F * peak(loud.left));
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
    auto out = models::testing::renderBridge(keyboard, events, seconds(0.2));

    models::PianoConfig retuned = sineConfig();
    retuned.tuning.a4Hz = 442.0;
    retuned.render.maxBlock = 128;
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(retuned));
    CHECK(keyboard.maxBlock == 128);

    const auto after = models::testing::renderBridge(keyboard, {}, seconds(0.5));
    out.insert(out.end(), after.begin(), after.end());

    // As in the re-strike test: a smooth sine of amplitude A changes by at most 2*pi*f/SR*A per
    // sample, and a click would be far bigger.
    const double limit = 2.0 * 2.0 * std::numbers::pi * 442.0 / sampleRate *
                         models::testing::struckPeak(sineConfig(), a4);
    CHECK(maxStep(out) < limit);
    // At the new pitch: as a key tuned there from the start sounds then, which a fortissimo's
    // stretch still holds a little sharp. Not quite as sharp: its first 0.2 s, at 440 Hz, lost a
    // little differently to the board's modes nearby (since 9.3's, closer together), so it rings
    // a little louder and its stretch holds it up to 0.25 Hz sharper, the gap closing as both die.
    auto tuned = models::testing::makeTestKeyboard(retuned);
    static_cast<void>(models::testing::renderBridge(tuned, events, seconds(0.2)));
    CHECK_THAT(
        measureFrequency(after),
        WithinAbs(measureFrequency(models::testing::renderBridge(tuned, {}, seconds(0.5))), 0.25));
    // It keeps ringing where it was: the loudest point is right after the change.
    CHECK_THAT(peak(after), WithinRel(heldLevel(models::StringConfig{}, 0.2), 0.02));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("a fading key takes the new release time") {
    const auto fadeWith = [](double releaseT60) {
        auto keyboard = makeKeyboard();
        const std::array events{ec::noteOn(0, a4, 1.0F), ec::noteOff(seconds(0.1), a4)};
        static_cast<void>(models::testing::renderBridge(keyboard, events, seconds(0.15)));
        models::PianoConfig config = models::testing::testConfig();
        config.string.releaseT60 = releaseT60;
        ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(config));
        const auto later = models::testing::renderBridge(keyboard, {}, seconds(0.5));
        return peak(std::span(later).last(seconds(0.05)));
    };
    // At the change the key has faded to about 0.06. With the built-in 0.25 s it is silent half
    // a second later; with 10 s it fades at the string's own pace instead (A4's held T60, about
    // 3.3 s), so half a second later it's still about a quarter as loud.
    CHECK(fadeWith(models::StringConfig{}.releaseT60) < 1e-3F);
    CHECK(fadeWith(10.0) > 0.01F);
}

TEST_CASE("a gain change fades in at once, without a click") {
    // A4 rings; the gain doubles. Over `fadeSeconds` it grows smoothly to twice what it was,
    // never jumping; from then on it's exactly twice as loud, ringing on as before.
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    auto kept = models::testing::makeTestPiano();
    auto changed = models::testing::makeTestPiano();
    static_cast<void>(ec::renderOffline(kept, events, seconds(0.1)));
    static_cast<void>(ec::renderOffline(changed, events, seconds(0.1)));
    models::PianoConfig louder = models::testing::testConfig();
    louder.string.gain = 2.0 * models::StringConfig{}.gain;
    ec::adoptSettings(changed, models::testing::makeTestPiano(louder));
    const auto before = ec::renderOffline(kept, {}, seconds(0.1));
    const auto after = ec::renderOffline(changed, {}, seconds(0.1));

    const std::size_t faded = seconds(models::fadeSeconds);
    REQUIRE(peak(before.left) > 0.01F);
    for (std::size_t i = 0; i < before.size(); ++i) {
        for (const auto& [was, now] : {std::pair{before.left[i], after.left[i]},
                                       std::pair{before.right[i], after.right[i]}}) {
            INFO("sample " << i);
            if (i >= faded) {
                // As in the test above, not to the bit.
                CHECK_THAT(now, WithinAbs(2.0F * was, 1e-5 * peak(after.left)));
            } else {
                // On the way, between what it was and twice that.
                const float slack = 1e-5F * peak(after.left);
                CHECK(std::abs(now) >= std::abs(was) - slack);
                CHECK(std::abs(now) <= (2.0F * std::abs(was)) + slack);
            }
        }
    }
}

// --- Decay and dampers
// --------------------------------------------------------------------------------

namespace {

/// A bridge that doesn't give: the board's modes solved to every frequency, and none of them.
/// On it a string loses only what it loses itself.
models::KeyBridge rigid() {
    models::KeyBridge bridge;
    bridge.upTo = std::numeric_limits<double>::infinity();
    return bridge;
}

/// The T60 of partial `number` of MIDI `note`'s string tuned to `pitch` hertz, with `config`, on
/// `bridge`, in seconds.
double t60(const models::StringConfig& config, int note, double pitch, int number,
           const models::KeyBridge& bridge) {
    return std::log(1000.0) / models::decayRate(config, note, pitch, number, bridge);
}

/// What partial `number` of `note`'s string loses to `bridge`, in nepers per second.
double bridgeLoss(const models::StringConfig& config, int note, double pitch, int number,
                  const models::KeyBridge& bridge) {
    return models::decayRate(config, note, pitch, number, bridge) -
           models::decayRate(config, note, pitch, number, rigid());
}

} // namespace

TEST_CASE("a held string decays by what it loses inside it, to the air and to the board") {
    const models::StringConfig config;
    const auto pitch = [](int note) { return ec::equalTemperament(note, 440.0); };
    // On a bridge that doesn't give, what it loses itself, worked out apart from the engine (a
    // model in analysis/tests/strings.py, from the concert grand's strings at equal temperament):
    // within a few percent.
    CHECK_THAT(t60(config, ec::lowestNote, pitch(ec::lowestNote), 1, rigid()),
               WithinRel(1157.0, 0.05));
    CHECK_THAT(t60(config, 60, pitch(60), 1, rigid()), WithinRel(88.8, 0.05));
    CHECK_THAT(t60(config, 60, pitch(60), 10, rigid()), WithinRel(5.02, 0.05));
    CHECK_THAT(t60(config, ec::highestNote, pitch(ec::highestNote), 1, rigid()),
               WithinRel(4.19, 0.05));
    // On the board, the bridge takes about T / L times the real part of the board's mobility there
    // as the strings feel it (`feltMobility`), at the partial's frequency, on top.
    const auto share = [&](int note, int number) {
        const double frequency =
            pitch(note) *
            models::partialRatio(number, models::inharmonicity(config, note, pitch(note)));
        return models::tension(config, note, pitch(note)) /
               (ec::curveAt(config.length, note) / 1000.0) *
               models::feltMobility(bridgeOf(note), frequency).real();
    };
    const auto loss = [&](int note, int number) {
        return bridgeLoss(config, note, pitch(note), number, bridgeOf(note));
    };
    // Clear of the board's modes, to within a few percent: the board gives a little differently
    // at the frequency the partial rings at, and its modes, less damped from 7.5 (loss 0.0119)
    // to 9.3 (0.023), sway its mobility a little more between them (C3 by 1.6%). Since 9.3's
    // scalloped ribs the board's modes lie closer, so fewer notes are clear of them: A4 is, C6 no
    // longer.
    for (const int note : {ec::lowestNote, 48, 63, 69}) {
        INFO("note " << note);
        CHECK(share(note, 1) > 0.0);
        CHECK_THAT(loss(note, 1), WithinRel(share(note, 1), 0.03));
    }
    // Above the modes solved, where the board is smooth, exactly: C8.
    CHECK_THAT(loss(ec::highestNote, 1), WithinRel(share(ec::highestNote, 1), 1e-9));
    // On one of them, A1 on the board's 54.5 Hz mode (since 9.3), the string and the mode ring as
    // one and share the mode's loss: the string loses about half the mode's rate, where T / L
    // Re(Y) would have it lose about the mode's whole rate, twice what it does.
    constexpr int a1 = 33;
    REQUIRE(models::resonance(bridgeOf(a1), pitch(a1)).has_value());
    const double modeRate =
        -models::resonance(bridgeOf(a1), pitch(a1)).value_or(models::BoardResonance{}).pole.real();
    CHECK_THAT(share(a1, 1), WithinRel(modeRate, 0.2));
    CHECK_THAT(loss(a1, 1), WithinRel(modeRate / 2.0, 0.2));
    CHECK(loss(a1, 1) < share(a1, 1) / 2.0);
}

TEST_CASE("the high partials die fastest") {
    // What a string loses itself grows with the partial's frequency: each partial of A4 dies
    // faster than the one below it.
    const models::StringConfig config;
    for (int number = 1; number < 32; ++number) {
        INFO("partial " << number);
        CHECK(models::decayRate(config, a4, 440.0, number + 1, rigid()) >
              models::decayRate(config, a4, 440.0, number, rigid()));
    }
}

TEST_CASE("a string's decay follows its design") {
    // On the same bridge point, the bridge takes T / L times the board's give, and
    // T / L = 4 mu L f0^2: at the same pitch, a longer string, tighter, gives it more, and so does
    // a heavier one.
    const models::StringConfig config;
    const double pitch = ec::equalTemperament(48, 440.0);
    const models::KeyBridge& bridge = bridgeOf(48);
    models::StringConfig longer = config;
    longer.length = ec::Curve{{ec::lowestNote, 1.5 * ec::curveAt(config.length, 48)}};
    models::StringConfig thicker = config;
    thicker.coreDiameter = ec::Curve{{ec::lowestNote, 1.2 * ec::curveAt(config.coreDiameter, 48)}};
    const double loss = bridgeLoss(config, 48, pitch, 1, bridge);
    CHECK_THAT(bridgeLoss(longer, 48, pitch, 1, bridge), WithinRel(1.5 * loss, 0.02));
    CHECK(bridgeLoss(thicker, 48, pitch, 1, bridge) > 1.2 * loss);
    // Stiffer steel (a higher Young's modulus) loses more of its high partials inside itself.
    models::StringConfig stiffer = config;
    stiffer.youngsModulus = ec::Curve{{ec::lowestNote, 404.0}};
    CHECK(models::decayRate(stiffer, 48, pitch, 30, rigid()) >
          models::decayRate(config, 48, pitch, 30, rigid()));
}

TEST_CASE("a held note dies away by itself at its decay rate") {
    auto keyboard = makeSineKeyboard();
    const std::array events{ec::noteOn(0, a4, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(2.0));
    const auto at = [&out](double s) {
        return static_cast<double>(peak(std::span(out).subspan(seconds(s), seconds(0.01))));
    };
    const models::StringConfig config;
    CHECK_THAT(at(1.0), WithinRel(heldLevel(config, 1.0), 0.01));
    CHECK_THAT(at(1.9) / at(0.9), WithinRel(std::exp(-decayOnBoard(config, a4, 440.0, 1)), 0.01));
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("keys above the highest damper ring on when released") {
    const auto render = [](int note, bool releaseIt) {
        auto keyboard = makeKeyboard();
        std::vector events{ec::noteOn(0, note, 1.0F)};
        if (releaseIt) {
            events.push_back(ec::noteOff(seconds(0.1), note));
        }
        return models::testing::renderBridge(keyboard, events, seconds(0.5));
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
    const auto out = models::testing::renderBridge(keyboard, events, seconds(2.5));
    CHECK(out.back() == 0.0F);
    CHECK(models::isSilent(stringKey(keyboard, ec::highestNote)));
}

TEST_CASE("a held key that has died away falls silent and stops") {
    // Without this a held string's level would decay on into denormals, which are slow.
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(2.5));
    CHECK(out.back() == 0.0F);
    const auto& key = stringKey(keyboard, ec::highestNote);
    CHECK_FALSE(key.state.released);
    CHECK(models::isSilent(key));
    CHECK(key.state.loudness == 0.0);
}

TEST_CASE("every key can have a damper, from the settings") {
    models::PianoConfig config = models::testing::testConfig();
    config.string.highestDamper = static_cast<std::size_t>(ec::highestNote);
    auto keyboard = models::testing::makeTestKeyboard(config);
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F),
                            ec::noteOff(seconds(0.1), ec::highestNote)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(0.5));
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
    // A harmonic C8 (4186 Hz) at 48 kHz: 5 partials fit below 24 kHz.
    CHECK(models::partialCount(64, 4186.0, 0.0, sampleRate) == 5);
    // A partial exactly at the Nyquist frequency is left out too.
    CHECK(models::partialCount(64, 1000.0, 0.0, sampleRate) == 23);
    CHECK(models::partialCount(10, 1000.0, 0.0, sampleRate) == 10);
    // A fundamental above the Nyquist frequency can't sound at all.
    CHECK(models::partialCount(64, 5000.0, 0.0, 8'000.0) == 0);
    // An inharmonic string's partials are counted where they really sound: with B = 0.01, the
    // 5th partial of a 1 kHz string is at 5.6 kHz, the 14th at 23.97 kHz and the 15th at 26.9 kHz.
    CHECK(models::partialCount(64, 1000.0, 0.01, sampleRate) == 14);

    const auto keyboard = makeKeyboard();
    CHECK(stringKey(keyboard, ec::lowestNote).coeffs.modeCount == models::maxModes);
    // C8 is stiff enough that its 5th partial (26.6 kHz) is above the Nyquist frequency.
    CHECK(stringKey(keyboard, ec::highestNote).coeffs.modeCount == 4);
    // Its one string's 4 modes are rendered as a whole group, padded with silent ones.
    CHECK(stringKey(keyboard, ec::highestNote).coeffs.renderedModes == models::modeLanes);
}

TEST_CASE(
    "the partials follow the stiff-string law; the hammer pushes them by their shape, and the "
    "bridge hears them by their slope") {
    const auto keyboard = makeKeyboard();
    const auto& key = stringKey(keyboard, a4);
    const models::HammerConfig hammer;
    const models::StringConfig config = models::testing::testConfig().string;
    const double tuned = models::tunedOnBoard(config, a4, 440.0, bridgeOf(a4));
    const double b = models::inharmonicity(config, a4, tuned);
    const double position = models::strikePosition(hammer, a4);
    const double modalMass =
        models::linearDensity(config, a4) * ec::curveAt(config.length, a4) / 1000.0 / 2.0;
    // A4 has the partials below 24 kHz: 38 of them, where a harmonic string has 54.
    REQUIRE(key.coeffs.modeCount == 38);
    for (std::size_t n = 0; n < key.coeffs.modeCount; ++n) {
        const int number = static_cast<int>(n) + 1;
        // The stiff string's partial, moved a little by the board's give at that frequency.
        const double hz = partialOnBoard(config, a4, 440.0, number).frequency;
        const double free = tuned * number * std::sqrt((1.0 + (b * number * number)) / (1.0 + b));
        const auto& mode = key.coeffs.modes.at(n);
        INFO("partial " << number);
        CHECK(std::abs(1200.0 * std::log2(hz / free)) < 5.0);
        // Turning by its own step, to single precision.
        CHECK_THAT(std::atan2(mode.sinStep, mode.cosStep),
                   WithinAbs(std::remainder(2.0 * std::numbers::pi * hz / sampleRate,
                                            2.0 * std::numbers::pi),
                             1e-6));
        // Heard in proportion to its number: its slope at the bridge, the far end.
        CHECK_THAT(mode.weight / key.coeffs.modes[0].weight,
                   WithinRel(number % 2 == 1 ? number : -number, 1e-6));
        // Pushed by its shape at the strike point, as a mode of mass mu L / 2 at its frequency.
        const double shape = std::sin(number * std::numbers::pi * position);
        const auto& strike = key.coeffs.strikeModes.at(n);
        CHECK_THAT(strike.shape, WithinAbs(shape, 1e-12));
        CHECK_THAT(strike.push, WithinAbs(shape / (modalMass * 2.0 * std::numbers::pi * hz), 1e-9));
    }
}

namespace {

/// A config whose every key has one plain string: `lengthMm` long, of `coreMm` steel wire.
models::StringConfig plainString(double lengthMm, double coreMm) {
    models::StringConfig config;
    config.length = {{ec::lowestNote, lengthMm}};
    config.coreDiameter = {{ec::lowestNote, coreMm}};
    config.woundStrings = 0;
    return config;
}

/// The index of MIDI `note`, a key on the keyboard (0 = A0).
std::size_t index(int note) {
    return static_cast<std::size_t>(note - ec::lowestNote);
}

/// Rigaud, David and Daudet's treble line of B, fitted over six pianos (JASA 133(5), 2013), which
/// step 3.1 used before the strings had a design.
double rigaudTreble(int note) {
    return std::exp((9.26e-2 * note) - 13.64);
}

} // namespace

TEST_CASE("a string's tension is what tunes it to its pitch") {
    // Chaigne, Chabassier and Duruflé's C#5 of a Steinway D (Vienna Talk 2015): 32.55 cm of
    // 0.92 mm wire at 687 N.
    const double cSharp5 = ec::equalTemperament(73, 440.0);
    CHECK_THAT(models::tension(plainString(325.5, 0.92), 73, cSharp5), WithinRel(687.0, 0.02));

    // T = 4 mu (L f0)^2: a quarter the length, or half the pitch, needs a sixteenth or a quarter of
    // the tension; the stiffness makes f0 a little below the pitch.
    const models::StringConfig string = plainString(400.0, 1.0);
    const double mu = models::steelDensity * std::numbers::pi * 1e-3 * 1e-3 / 4.0;
    CHECK_THAT(models::linearDensity(string, 60), WithinRel(mu, 1e-12));
    const double b = models::inharmonicity(string, 60, 262.0);
    CHECK_THAT(models::tension(string, 60, 262.0),
               WithinRel(4.0 * mu * 0.4 * 0.4 * 262.0 * 262.0 / (1.0 + b), 1e-12));

    // A wound string: copper, close-wound, adds rho pi^2 w (d + w) / 4 a metre, and only on the
    // keys that are wound.
    models::StringConfig wound = plainString(1500.0, 1.2);
    wound.woundStrings = 2;
    wound.windingDiameter = {{ec::lowestNote, 1.5}};
    const double core = models::steelDensity * std::numbers::pi * 1.2e-3 * 1.2e-3 / 4.0;
    const double winding = models::copperDensity * std::numbers::pi * std::numbers::pi * 1.5e-3 *
                           (1.2e-3 + 1.5e-3) / 4.0;
    CHECK_THAT(models::linearDensity(wound, ec::lowestNote + 1), WithinRel(core + winding, 1e-12));
    CHECK_THAT(models::linearDensity(wound, ec::lowestNote + 2), WithinRel(core, 1e-12));
}

TEST_CASE("the built-in strings are the Steinway D's, at its published tensions") {
    const models::StringConfig config;
    // Chabassier and Duruflé's six measured strings, at their pitches and tensions (INRIA RT-0425,
    // appendix A). Their wound strings come out at their tension too, as a core and its winding.
    const std::array<std::tuple<int, double, double>, 6> measured{{
        {27, 38.98, 1773.0},
        {36, 65.56, 915.0},
        {53, 175.01, 766.0},
        {73, 555.6, 695.0},
        {91, 1571.35, 689.0},
        {96, 2098.32, 670.0},
    }};
    for (const auto& [note, pitch, newtons] : measured) {
        INFO("note " << note);
        CHECK_THAT(models::tension(config, note, pitch), WithinRel(newtons, 0.01));
    }

    // Every string within the range real scales use, summing to about 20 tonnes as strung (Steinway
    // gives the D's as 20.4 tonnes).
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, config);
    double total = 0.0;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const double newtons = models::tension(config, note, pitches.at(index(note)));
        INFO("note " << note);
        CHECK(newtons > 500.0);
        CHECK(newtons < 1800.0);
        total += static_cast<double>(models::stringCount(config, note)) * newtons;
    }
    const double tonnes = total / 9.81 / 1000.0;
    CHECK(tonnes > 18.0);
    CHECK(tonnes < 23.0);
}

TEST_CASE("the strings' stiffness comes from their design") {
    // B = pi^3 E d^4 / (64 T L^2) on the core (Fletcher 1964).
    const models::StringConfig string = plainString(400.0, 1.0);
    const double pitch = 262.0;
    const double expected = std::pow(std::numbers::pi, 3) * 202e9 * std::pow(1e-3, 4) /
                            (64.0 * models::tension(string, 60, pitch) * 0.4 * 0.4);
    CHECK_THAT(models::inharmonicity(string, 60, pitch), WithinRel(expected, 1e-12));
    // The winding adds weight, not stiffness: the same core, wound, needs more tension, so its B
    // is lower.
    models::StringConfig wound = string;
    wound.woundStrings = ec::keyCount;
    wound.windingDiameter = {{ec::lowestNote, 0.5}};
    CHECK(models::inharmonicity(wound, 60, pitch) < 0.5 * expected);

    // The built-in strings: within about 20% of step 3.1's fitted curve over the plain strings (up
    // to 22% below it in the top octave), and a jump up where the bass bridge ends (F2, MIDI 41)
    // and the strings get longer.
    const models::StringConfig config;
    const auto pitches = models::stretchTuning(ec::TuningConfig{}, config);
    const auto b = [&](int note) {
        return models::inharmonicity(config, note, pitches.at(index(note)));
    };
    for (int note = 41; note <= ec::highestNote; ++note) {
        INFO("note " << note);
        CHECK(b(note) / rigaudTreble(note) > 0.75);
        CHECK(b(note) / rigaudTreble(note) < 1.2);
    }
    CHECK(b(41) > b(40));
    CHECK(b(ec::highestNote) > 0.015);

    // The scale multiplies every key's, down to harmonic strings at 0.
    models::StringConfig stiffer = config;
    stiffer.inharmonicity = 2.0;
    CHECK_THAT(models::inharmonicity(stiffer, 60, 262.0),
               WithinRel(2.0 * models::inharmonicity(config, 60, 262.0), 1e-12));
    models::StringConfig flexible = config;
    flexible.inharmonicity = 0.0;
    CHECK(models::inharmonicity(flexible, ec::lowestNote, 27.5) == 0.0);
}

TEST_CASE("an absurdly stiff string is held at the largest B, with a positive tension") {
    // A short thick bar tuned low: its stiffness alone would sound above its pitch.
    const models::StringConfig bar = plainString(10.0, 10.0);
    CHECK(models::inharmonicity(bar, ec::lowestNote, 27.5) == models::maxStringInharmonicity);
    CHECK(models::tension(bar, ec::lowestNote, 27.5) > 0.0);
    CHECK(std::isfinite(models::tension(bar, ec::lowestNote, 27.5)));
}

TEST_CASE("the first partial is the key's pitch") {
    for (const double b : {0.0, 1e-4, 0.03}) {
        CHECK(models::partialRatio(1, b) == 1.0);
    }
    CHECK(models::partialRatio(7, 0.0) == 7.0);
    CHECK_THAT(models::partialRatio(10, 0.01), WithinRel(10.0 * std::sqrt(2.0 / 1.01), 1e-12));

    // A stiff key, as a sine, in strict equal temperament: its mode turns at exactly its
    // equal-tempered pitch. (Its sound is checked on the turn itself: a fortissimo sounds a little
    // sharp while it's loud, as the stretch tests check, and a sound quiet enough not to is too
    // quiet to time this closely.)
    models::PianoConfig config = sineConfig();
    config.tuning.stretch = 0.0;
    const auto keyboard = models::testing::makeTestKeyboard(config);
    const models::ModeCoeffs& mode = stringKey(keyboard, 96).coeffs.modes[0];
    const double turns =
        std::atan2(static_cast<double>(mode.sinStep), static_cast<double>(mode.cosStep)) *
        sampleRate / (2.0 * std::numbers::pi);
    CHECK_THAT(turns, WithinRel(ec::equalTemperament(96, 440.0), 1e-6));
}

TEST_CASE("harmonic strings (inharmonicity 0) change nothing but the partials' frequencies") {
    models::PianoConfig harmonic = models::testing::testConfig();
    harmonic.string.inharmonicity = 0.0;
    // Both in strict equal temperament, so the two share their pitches: on the board, whose give
    // moves each partial a little, even harmonic strings' octaves are tuned a little wide.
    harmonic.tuning.stretch = 0.0;
    const auto flexible = models::testing::makeTestKeyboard(harmonic);
    models::PianoConfig stiffConfig = models::testing::testConfig();
    stiffConfig.tuning.stretch = 0.0;
    const auto stiff = models::testing::makeTestKeyboard(stiffConfig);
    for (const int note : {ec::lowestNote, a4}) {
        const auto& a = stringKey(flexible, note).coeffs;
        const auto& b = stringKey(stiff, note).coeffs;
        INFO("note " << note);
        // Every partial at a whole multiple of the strings' pitch (moved a little by the board's
        // give at its frequency), as many as fit below the Nyquist frequency, heard by its
        // slope, and decaying at that frequency's pace: a harmonic string, as in milestone 2.
        const double pitch = ec::equalTemperament(note, 440.0);
        REQUIRE(a.modeCount == models::partialCount(models::maxModes, pitch, 0.0, sampleRate));
        const models::StringConfig config = harmonic.string;
        const double tuned = models::tunedOnBoard(config, note, pitch, bridgeOf(note));
        for (std::size_t n = 0; n < a.modeCount; ++n) {
            const int number = static_cast<int>(n) + 1;
            INFO("partial " << number);
            const models::UnisonMode partial = partialOnBoard(config, note, pitch, number);
            CHECK(std::abs(1200.0 * std::log2(partial.frequency / (tuned * number))) < 10.0);
            const double step = std::atan2(a.modes.at(n).sinStep, a.modes.at(n).cosStep);
            CHECK_THAT(step, WithinAbs(std::remainder(2.0 * std::numbers::pi * partial.frequency /
                                                          sampleRate,
                                                      2.0 * std::numbers::pi),
                                       1e-6));
            CHECK_THAT(a.modes.at(n).weight / a.modes[0].weight,
                       WithinRel(number % 2 == 1 ? number : -number, 1e-6));
            CHECK_THAT(a.modes.at(n).heldDecay,
                       WithinRel(std::exp(-partial.decayRate / sampleRate), 1e-6));
        }
        // The fundamental and its pace are the same either way.
        CHECK(a.modes[0].cosStep == b.modes[0].cosStep);
        CHECK(a.modes[0].heldDecay == b.modes[0].heldDecay);
        CHECK(a.modes[0].releasedDecay == b.modes[0].releasedDecay);
    }
}

TEST_CASE("new settings while the hammer touches keep every mode turning at its own rate") {
    // A2 struck, then 1 ms in, while the hammer still touches, a harder felt (more substeps) and
    // fewer modes. The modes the new settings drop keep ringing until the next strike; their
    // turn over a substep is rescaled to the new substep, so per second they turn as before.
    const std::array events{ec::noteOn(0, 45, 1.0F)};
    auto keyboard = makeKeyboard();
    auto out = models::testing::renderBridge(keyboard, events, seconds(0.001));
    const models::StringKey was = stringKey(keyboard, 45);
    REQUIRE(was.state.hammer.flying);
    models::PianoConfig changed = models::testing::testConfig();
    changed.hammer.feltStiffness = ec::Curve{{ec::lowestNote, 1e12}};
    changed.string.detail = 8;
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(changed));
    const models::StringKey& now = stringKey(keyboard, 45);
    REQUIRE(now.coeffs.hammer.step != was.coeffs.hammer.step);
    REQUIRE(now.coeffs.modeCount < was.coeffs.modeCount);
    const auto perSecond = [](const models::StringKey& key, std::size_t n) {
        const auto& mode = key.coeffs.strikeModes.at(n);
        return std::atan2(mode.sinStep, mode.cosStep) / key.coeffs.hammer.step;
    };
    for (std::size_t n = now.coeffs.modeCount; n < was.coeffs.modeCount; ++n) {
        INFO("mode " << n);
        CHECK_THAT(perSecond(now, n), WithinRel(perSecond(was, n), 1e-9));
    }

    // The felt changes at once, and the sound carries on without a jump.
    const auto after = models::testing::renderBridge(keyboard, {}, seconds(0.02));
    const std::size_t at = out.size();
    out.insert(out.end(), after.begin(), after.end());
    double before = 0.0;
    for (std::size_t i = 1; i < at; ++i) {
        before = std::max(before, static_cast<double>(std::abs(out[i] - out[i - 1])));
    }
    CHECK(std::abs(out[at] - out[at - 1]) <= before);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("a ringing key bends to new stiffness without a click") {
    // A2, struck, then made twice as stiff while it rings: its partials move up smoothly.
    const std::array events{ec::noteOn(0, 45, 1.0F)};
    auto keyboard = makeKeyboard();
    auto out = models::testing::renderBridge(keyboard, events, seconds(0.2));
    models::PianoConfig stiffer = models::testing::testConfig();
    stiffer.string.inharmonicity = 2.0;
    ec::adoptSettings(keyboard, models::testing::makeTestKeyboard(stiffer));
    const auto after = models::testing::renderBridge(keyboard, {}, seconds(0.2));

    // The step across the change is no bigger than the steps just before it.
    const std::size_t at = out.size();
    out.insert(out.end(), after.begin(), after.end());
    double before = 0.0;
    for (std::size_t i = at - seconds(0.01); i < at; ++i) {
        before = std::max(before, static_cast<double>(std::abs(out[i] - out[i - 1])));
    }
    CHECK(std::abs(out[at] - out[at - 1]) <= before);
    CHECK(stringKey(keyboard, 45).coeffs.modes[9].cosStep ==
          stringKey(models::testing::makeTestKeyboard(stiffer), 45).coeffs.modes[9].cosStep);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("the strike needs the partials its contact covers") {
    // Each partial's force on the bridge comes from its own physics, but while the hammer is on
    // the string it feels them all: a string with fewer gives differently under it, so the hammer
    // pushes the fundamental differently. Once the partials reach past what the contact feels,
    // more change nothing; a single partial strikes quite unlike the whole string. The heavy
    // hammers (Chabassier and Duruflé's, step 7.2) feel high partials: A2's strike settles by its
    // 16th partial (about 1.8 kHz), A4's by its 32nd (about 14 kHz), A5's only with all it has.
    const auto fundamental = [](int note, std::size_t detail) {
        models::PianoConfig config = models::testing::testConfig();
        config.string.detail = detail;
        config.string.inharmonicity = 0.0;
        auto keyboard = models::testing::makeTestKeyboard(config);
        const std::array events{ec::noteOn(0, note, 1.0F)};
        const auto out = models::testing::renderBridge(keyboard, events, seconds(0.2));
        return amplitudeAt(std::span(out).subspan(seconds(0.05), seconds(0.1)),
                           ec::equalTemperament(note, 440.0));
    };
    struct Case {
        int note;
        std::size_t enough; ///< partials where the strike has settled
    };
    for (const Case& each : {Case{.note = 45, .enough = 16}, Case{.note = a4, .enough = 32},
                             Case{.note = 81, .enough = 24}}) {
        INFO("note " << each.note);
        const double full = fundamental(each.note, models::maxModes);
        CHECK_THAT(fundamental(each.note, each.enough), WithinRel(full, 0.015));
        CHECK(std::abs(std::log(fundamental(each.note, 1) / full)) > std::log(1.15));
    }
    const double top = fundamental(ec::highestNote, models::maxModes);
    CHECK(std::abs(std::log(fundamental(ec::highestNote, 1) / top)) > std::log(1.15));
}

TEST_CASE("a faster hammer is louder") {
    // The touch's fastest hammer is how hard the loudest velocity strikes: faster is louder, and
    // brighter too (see the hammer tests). A touch turned around, its slowest faster than its
    // fastest, strikes hardest at the softest velocity.
    const auto loudest = [](double slowest, double fastest, float velocity) {
        models::PianoConfig config = models::testing::testConfig();
        config.touch.slowestHammer = slowest;
        config.touch.fastestHammer = fastest;
        auto keyboard = models::testing::makeTestKeyboard(config);
        const std::array events{ec::noteOn(0, a4, velocity)};
        return peak(models::testing::renderBridge(keyboard, events, seconds(0.2)));
    };
    CHECK(loudest(0.1, 12.0, 1.0F) > loudest(0.1, 3.0, 1.0F));
    CHECK(loudest(8.0, 2.0, 1.0F / 127.0F) > loudest(8.0, 2.0, 1.0F));
}

TEST_CASE("a touch change is heard from the next strike") {
    // A4 rings; the touch changes. Until it's struck again it rings exactly as before; struck
    // again, its hammer flies at the new touch's speed.
    const models::PianoConfig before = models::testing::testConfig();
    models::PianoConfig after = before;
    after.touch.fastestHammer = 3.0;
    after.touch.weight = 0.5;
    const std::array events{ec::noteOn(0, a4, 1.0F)};

    auto kept = models::testing::makeTestKeyboard(before);
    auto adopting = models::testing::makeTestKeyboard(before);
    static_cast<void>(models::testing::renderBridge(kept, events, seconds(0.1)));
    static_cast<void>(models::testing::renderBridge(adopting, events, seconds(0.1)));
    ec::adoptSettings(adopting, models::testing::makeTestKeyboard(after));
    CHECK(models::testing::renderBridge(adopting, {}, seconds(0.1)) ==
          models::testing::renderBridge(kept, {}, seconds(0.1)));

    const std::array again{ec::noteOn(0, a4, 1.0F)};
    static_cast<void>(models::testing::renderBridge(adopting, again, 1));
    CHECK_THAT(stringKey(adopting, a4).state.hammer.speed, WithinRel(3.0, 0.05));
    CHECK(adopting.diagnostics.total == 0);
}

TEST_CASE("a stiff string's peak wanders near a harmonic one's, and it's no quieter") {
    // Stiffness moves the partials, and changes their levels only where their real frequency
    // matters (the felt's force has less to give a partial pushed higher, and some go past the
    // Nyquist frequency). Its waveform changes shape as its partials drift out of step, so its
    // peak wanders: never more than a few tenths above a harmonic string's. In the middle a stiff
    // string is about as loud (its RMS, within about 1 dB) as a harmonic one. In the bass, the
    // bridge feels a harmonic string as sharp pulses, every partial in step, which stiffness smears
    // out: at the same peak the stiff string carries more, so it was louder (A0 about 4 dB). On
    // 9.3's scalloped board, A0's low partials meet its lowest modes (54.5 and 80.6 Hz), which
    // take more from the stiff string's, a little sharp, than the harmonic one's: about as loud
    // now (0.2 dB quieter), no more than 1 dB quieter.
    const auto render = [](int note, double inharmonicity) {
        models::PianoConfig config = models::testing::testConfig();
        config.string.inharmonicity = inharmonicity;
        auto keyboard = models::testing::makeTestKeyboard(config);
        const std::array events{ec::noteOn(0, note, 1.0F)};
        return models::testing::renderBridge(keyboard, events, seconds(1.0));
    };
    const auto rms = [](std::span<const float> samples) {
        double sum = 0.0;
        for (const float sample : samples) {
            sum += static_cast<double>(sample) * static_cast<double>(sample);
        }
        return std::sqrt(sum / static_cast<double>(samples.size()));
    };
    for (const int note : {ec::lowestNote, a4}) {
        INFO("note " << note);
        const auto stiff = render(note, 1.0);
        const auto harmonic = render(note, 0.0);
        const auto settled = [](const std::vector<float>& out) {
            return std::span(out).last(seconds(0.5));
        };
        const double louder = rms(settled(stiff)) / rms(settled(harmonic));
        if (note == a4) {
            CHECK_THAT(louder, WithinRel(1.0, 0.13));
        } else {
            CHECK(louder > 0.89);
            CHECK(louder < 2.0);
        }
        CHECK(peak(settled(stiff)) < 1.4 * peak(harmonic));
    }
}

TEST_CASE("a detail of 1 is a pure sine at the fundamental") {
    auto keyboard = makeSineKeyboard();
    REQUIRE(stringKey(keyboard, a4).coeffs.modeCount == 1);
    const std::array events{ec::noteOn(0, a4, softly)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(1.0));
    CHECK_THAT(measureFrequency(std::span(out).subspan(seconds(0.01))), WithinAbs(440.0, 0.01));
}

TEST_CASE("hammer and detail changes are heard from the next strike") {
    // A2 struck with 16 partials, then given new hammers and a single partial while it rings.
    models::PianoConfig rich = models::testing::testConfig();
    rich.string.detail = 16;
    models::PianoConfig changed = sineConfig();
    changed.hammer.feltStiffness = ec::Curve{{36, 1.6e9}, {60, 1.8e10}, {96, 4e12}};
    const std::array events{ec::noteOn(0, 45, 1.0F)};

    auto kept = models::testing::makeTestKeyboard(rich);
    auto adopting = models::testing::makeTestKeyboard(rich);
    static_cast<void>(models::testing::renderBridge(kept, events, seconds(0.1)));
    static_cast<void>(models::testing::renderBridge(adopting, events, seconds(0.1)));
    ec::adoptSettings(adopting, models::testing::makeTestKeyboard(changed));

    // Until it's struck again it rings exactly as before: no partial jumps or drops out.
    const auto ringing = models::testing::renderBridge(adopting, {}, seconds(0.1));
    CHECK(ringing == models::testing::renderBridge(kept, {}, seconds(0.1)));

    // Struck again, it has the new settings: one partial.
    const std::array again{ec::noteOn(0, 45, 1.0F)};
    static_cast<void>(models::testing::renderBridge(adopting, again, seconds(0.01)));
    CHECK(stringKey(adopting, 45).state.soundingModes == models::modeLanes);
    CHECK(stringKey(adopting, 45).state.modes[1].weight == 0.0F);
    CHECK(adopting.diagnostics.total == 0);
}

TEST_CASE("a partial that starts sounding at a strike starts from rest") {
    // Struck with one partial, the others don't sound; given every partial and struck again,
    // they start from rest rather than wherever they were left, for the hammer to push.
    auto keyboard = makeSineKeyboard();
    const std::array events{ec::noteOn(0, 45, 1.0F)};
    static_cast<void>(models::testing::renderBridge(keyboard, events, seconds(0.1)));
    ec::adoptSettings(keyboard, makeKeyboard());
    const std::size_t a2 = 45 - ec::lowestNote;
    keyboard.keys[a2] = models::strike(keyboard.keys[a2], 1.0F);
    const auto& key = stringKey(keyboard, 45);
    REQUIRE(key.state.soundingModes == models::maxModes);
    for (std::size_t n = models::modeLanes; n < models::maxModes; ++n) {
        CHECK(key.state.modes.at(n).sin == 0.0F);
        CHECK(key.state.modes.at(n).cos == 0.0F);
    }
    // The fundamental rings on, in the strings' shared motion while the hammer pushes it.
    CHECK(key.state.shared[0].sin != 0.0F);
}

TEST_CASE("the sound doesn't depend on how it's cut into blocks") {
    const auto render = [](std::size_t maxBlock) {
        models::PianoConfig config = models::testing::testConfig();
        config.render.maxBlock = maxBlock;
        auto keyboard = models::testing::makeTestKeyboard(config);
        const std::array events{ec::noteOn(0, 33, 1.0F), ec::noteOn(1001, a4, 0.7F),
                                ec::noteOff(seconds(0.3), 33)};
        return models::testing::renderBridge(keyboard, events, seconds(0.5));
    };
    CHECK(render(256) == render(37));
}

// --- Partial decay
// --------------------------------------------------------------------------------

TEST_CASE("each partial decays at the pace its losses give it") {
    const auto keyboard = makeKeyboard();
    const auto& key = stringKey(keyboard, a4);
    const models::StringConfig config;
    // Where a partial lies on one of the board's modes (A4's 2nd, on its 876 Hz mode since 9.3's
    // scalloped ribs), the string and the mode ring as one (`models::unison`), and it decays a
    // few percent apart from its losses alone.
    constexpr int onMode = 2;
    for (std::size_t n = 0; n < key.coeffs.modeCount; ++n) {
        const int number = static_cast<int>(n) + 1;
        INFO("partial " << number);
        const double rate = decayOnBoard(config, a4, 440.0, number);
        if (number == onMode) {
            const double held = -std::log(static_cast<double>(key.coeffs.modes.at(n).heldDecay));
            CHECK_THAT(held * sampleRate, WithinRel(rate, 0.05));
            continue;
        }
        CHECK_THAT(key.coeffs.modes.at(n).heldDecay, WithinRel(std::exp(-rate / sampleRate), 1e-6));
    }
    // Faster the higher it is.
    CHECK(key.coeffs.modes[30].heldDecay < key.coeffs.modes[10].heldDecay);
}

TEST_CASE("released, a damped partial dies at the damper's pace or its own, whichever is faster") {
    const auto keyboard = makeKeyboard();
    const auto& key = stringKey(keyboard, a4); // damped
    const models::StringConfig config = models::testing::testConfig().string;
    const double damper = std::log(1000.0) / config.releaseT60;
    for (std::size_t n = 0; n < key.coeffs.modeCount; ++n) {
        const int number = static_cast<int>(n) + 1;
        const double own = partialOnBoard(config, a4, 440.0, number).decayRate;
        INFO("partial " << number);
        CHECK_THAT(key.coeffs.modes.at(n).releasedDecay,
                   WithinRel(std::exp(-std::max(own, damper) / sampleRate), 1e-6));
    }
    // Undamped (C8): releasing changes nothing.
    const auto& top = stringKey(keyboard, ec::highestNote);
    CHECK_FALSE(top.coeffs.releaseChangesDecay);
    CHECK(key.coeffs.releaseChangesDecay);
}

TEST_CASE("a held partial's size follows its decay") {
    const auto sizesAt = [](double s) {
        auto keyboard = makeKeyboard();
        const std::array events{ec::noteOn(0, 45, 1.0F)}; // A2
        static_cast<void>(models::testing::renderBridge(keyboard, events, seconds(s)));
        return stringKey(keyboard, 45).state.modes;
    };
    const auto early = sizesAt(0.5);
    const auto late = sizesAt(1.0);
    const models::StringConfig config = models::testing::testConfig().string;
    // A2's stretched pitch, on the board.
    const double a2 =
        models::stretchTuning(ec::TuningConfig{}, config, pianolab::testing::builtInBridges(config))
            .at(45 - ec::lowestNote);
    for (const int number : {1, 2, 10, 30}) {
        INFO("partial " << number);
        const auto n = static_cast<std::size_t>(number - 1);
        const double expected = std::exp(-partialOnBoard(config, 45, a2, number).decayRate * 0.5);
        CHECK_THAT(late.at(n).radius / early.at(n).radius, WithinRel(expected, 1e-3));
    }
}

TEST_CASE("a re-strike meets the string as it's moving") {
    // A2 struck, then struck again 0.3 s later. The felt's force depends on where the string is
    // and how fast it moves, so the re-strike isn't the strike of a string at rest added to the
    // ringing one.
    const std::size_t again = seconds(0.3) + 123; // mid-chunk
    const auto render = [](const std::vector<ec::TimedEvent>& events) {
        auto keyboard = makeKeyboard();
        auto out = models::testing::renderBridge(keyboard, events, seconds(0.4));
        CHECK(keyboard.diagnostics.total == 0);
        return out;
    };
    const auto both = render({ec::noteOn(0, 45, 1.0F), ec::noteOn(again, 45, 1.0F)});
    const auto first = render({ec::noteOn(0, 45, 1.0F)});
    const auto second = render({ec::noteOn(again, 45, 1.0F)});
    double difference = 0.0;
    for (std::size_t i = again; i < both.size(); ++i) {
        difference =
            std::max(difference, static_cast<double>(std::abs(both[i] - (first[i] + second[i]))));
    }
    CHECK(difference > 0.01 * models::StringConfig{}.gain);
}

TEST_CASE("a partial faded beyond hearing stops") {
    auto keyboard = makeKeyboard();
    const std::array events{ec::noteOn(0, 45, 1.0F)};
    static_cast<void>(models::testing::renderBridge(keyboard, events, seconds(1.0)));
    const auto& top = stringKey(keyboard, 45).state.modes.at(63);
    CHECK(top.radius == 0.0F);
    CHECK(top.cos == 0.0F);
    CHECK(top.sin == 0.0F);
}

// --- The sustain pedal
// ----------------------------------------------------------------------------

TEST_CASE("re-striking a key under the sustain pedal does not click") {
    auto keyboard = makeSineKeyboard();
    const std::size_t restrikeAt = seconds(0.3) + 123; // mid-block, arbitrary phase
    const std::array events{ec::noteOn(0, a4, 0.3F), ec::sustainPedal(100, true),
                            ec::noteOff(seconds(0.1), a4), ec::noteOn(restrikeAt, a4, 1.0F)};
    const auto out = models::testing::renderBridge(keyboard, events, seconds(0.6));

    // As for a held key (see above): a click would be far bigger than a sine's steepest step.
    const double maxAmplitude = models::testing::struckPeak(sineConfig(), a4);
    const double limit = 2.0 * 2.0 * std::numbers::pi * 440.0 / sampleRate * maxAmplitude;
    double maxStep = 0.0;
    for (std::size_t i = 1; i < out.size(); ++i) {
        maxStep = std::max(maxStep, static_cast<double>(std::abs(out[i] - out[i - 1])));
    }
    CHECK(maxStep < limit);
    CHECK_FALSE(stringKey(keyboard, a4).state.released);
    CHECK(keyboard.diagnostics.total == 0);
}

TEST_CASE("the pedal going down lifts the damper off a string still dying under it") {
    // Released at 0.2 s, caught by the pedal at 0.3 s: from there it decays as if held.
    const std::array events{ec::noteOn(0, a4, 1.0F), ec::noteOff(seconds(0.2), a4),
                            ec::sustainPedal(seconds(0.3), true)};
    const auto levelAt = [&events](double at) {
        auto keyboard = makeKeyboard();
        static_cast<void>(models::testing::renderBridge(keyboard, events, seconds(at)));
        // Rendered past the pedal (which comes at the first sample after 0.3 s), it's caught.
        CHECK(stringKey(keyboard, a4).state.released == (at <= 0.3));
        // The fundamental's size: it decays at the string's own pace.
        return static_cast<double>(stringKey(keyboard, a4).state.modes[0].radius);
    };
    const double caught = levelAt(0.3);
    const double later = levelAt(0.8);
    // Within 0.3%: A4's fundamental lies near the board's 418 Hz mode (since 9.3), which sways
    // its decay a little from its losses alone (see `models::unison`).
    const double held = std::exp(-decayOnBoard(models::StringConfig{}, a4, 440.0, 1) * 0.5);
    CHECK_THAT(later / caught, WithinRel(held, 3e-3));
}

TEST_CASE("a piano string's own losses stay under what real pianos' high partials lose") {
    // The reference pianos' partials lose 14 to 16 dB/s over their first second from 1 to 4 kHz,
    // all their losses together (step 7.3). A4's string alone, on a bridge that doesn't give,
    // loses less than their most up to its 7th partial, at 3.1 kHz, and most of that is its steel's
    // viscoelasticity: the heat flowing across the bent wire peaks far below the partials and
    // takes little.
    const models::StringConfig config;
    const double decibels = 20.0 / std::numbers::ln10;
    for (int number = 3; number <= 7; ++number) {
        INFO("partial " << number);
        const auto losses = models::lossesOf(config, a4, 440.0, number, rigid());
        CHECK(losses.total() * decibels < 16.0);
        CHECK(losses.heat < 0.05 * losses.steel);
        CHECK(losses.bridge == 0.0);
        CHECK_THAT(losses.total(),
                   WithinRel(models::decayRate(config, a4, 440.0, number, rigid()), 1e-12));
    }
}
