// Tests for hearing the board (step 6.5): the board's modes ringing, driven by every key, and
// what reaches the player's two ears, from the bench. How it all sounds (pitch, partials, decay)
// is measured on the sum of the ears by the sound-quality tests (analysis/tests/test_sound.py).

#include "harness.hpp"

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/board_sound.hpp>
#include <pianolab/models/hearing.hpp>
#include <pianolab/models/key_hearing.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/soundboard.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using models::testing::sampleRate;

namespace {

/// `s` seconds, in samples.
std::size_t seconds(double s) {
    return static_cast<std::size_t>(s * sampleRate);
}

/// The root mean square of `samples`.
double rms(std::span<const float> samples) {
    double sum = 0.0;
    for (const float sample : samples) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

/// The largest absolute sample value.
double peak(std::span<const float> samples) {
    double result = 0.0;
    for (const float sample : samples) {
        result = std::max(result, std::abs(static_cast<double>(sample)));
    }
    return result;
}

/// The largest change between neighbouring samples: a click shows up as a big one.
double maxStep(std::span<const float> samples) {
    double result = 0.0;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        result = std::max(result, static_cast<double>(std::abs(samples[i] - samples[i - 1])));
    }
    return result;
}

/// How much louder `note` struck alone is in the left ear than the right, in dB, over its first
/// half second.
double leansLeft(int note) {
    auto piano = models::testing::makeTestPiano(models::testing::unisonConfig());
    const std::array events{ec::noteOn(0, note, 0.8F)};
    const auto out = ec::renderOffline(piano, events, seconds(0.5));
    return 20.0 * std::log10(rms(out.left) / rms(out.right));
}

/// The board's own sound when `note` is struck alone as hard as it goes on the whole piano built
/// from `config`: what it makes less what the same piano makes with nothing pushing on the board,
/// whose strings are heard only directly. Both ears summed, over `length`.
std::vector<float> boardAlone(const models::PianoConfig& config, int note, std::size_t length) {
    const std::array events{ec::noteOn(0, note, 1.0F)};
    auto piano = models::testing::makeTestPiano(config);
    auto unpushed = models::testing::makeTestPiano(config);
    std::ranges::fill(unpushed.body.push, 0.0F);
    const auto with = ec::renderOffline(piano, events, length);
    const auto without = ec::renderOffline(unpushed, events, length);
    std::vector<float> board(length);
    for (std::size_t i = 0; i < length; ++i) {
        board[i] = (with.left[i] + with.right[i]) - (without.left[i] + without.right[i]);
    }
    return board;
}

} // namespace

// --- The two ears
// -------------------------------------------------------------------------------

TEST_CASE("the head shades the far ear more as the pitch rises") {
    const double radius = models::Listener{}.radius;
    // Low down, sound bends round the head: every direction alike.
    CHECK_THAT(std::abs(models::headShadow(20.0, -1.0, radius)), WithinAbs(1.0, 0.01));
    CHECK_THAT(std::abs(models::headShadow(20.0, 1.0, radius)), WithinAbs(1.0, 0.01));
    // High up, head-on is lifted by up to 6 dB and the shadow 150 degrees round cuts by up to 20,
    // which the shelf only nears at the top of hearing (about 19 dB down at 20 kHz).
    const double far = std::cos(150.0 / 180.0 * std::numbers::pi);
    CHECK_THAT(std::abs(models::headShadow(20'000.0, 1.0, radius)), WithinRel(2.0, 0.02));
    CHECK_THAT(std::abs(models::headShadow(20'000.0, far, radius)), WithinRel(0.1, 0.2));
    CHECK(std::abs(models::headShadow(2'000.0, far, radius)) <
          std::abs(models::headShadow(500.0, far, radius)));
}

TEST_CASE("the player sits at middle C, before the board as it lies") {
    const models::SoundboardConfig grand;
    const auto grandLayout = models::layOutSoundboard(grand, models::StringConfig{});
    const models::Listener atGrand = models::listenerFor(grand, grandLayout);
    const auto middleC = grandLayout.keys.at(static_cast<std::size_t>(60 - ec::lowestNote));
    CHECK(atGrand.head.x == middleC.start.x);
    CHECK(atGrand.head.y < middleC.start.y); // in front of the strings, toward the player
    CHECK(atGrand.head.z > 0.0);             // above the board
    // The left ear on the bass side, a head's width from the right.
    CHECK(atGrand.ears[0].x < atGrand.ears[1].x);
    CHECK_THAT(atGrand.ears[1].x - atGrand.ears[0].x, WithinRel(2.0 * atGrand.radius, 1e-12));

    models::SoundboardConfig upright = models::uprightBoard;
    upright.upright = 1;
    const models::Listener atUpright =
        models::listenerFor(upright, models::layOutSoundboard(upright, models::StringConfig{}));
    CHECK(atUpright.head.z > 0.0);
    CHECK(atUpright.head.z != atGrand.head.z);
}

TEST_CASE("from the bench, the middle leans left and the treble right") {
    // The grand's board is widest along its straight bass-side spine, so its modes reach the left
    // ear better; the treble's bridge is close and to the right, and the head shades its high
    // partials from the left ear. The lowest notes are about even: they bend round the head.
    // Heard from both faces (7.4), the middle leans less than 6.5's top face alone had it (about
    // 1 dB, where the binaural reference has it within 3 dB of even), but still left: with the
    // rim fitted to the references (7.5, 240 mm), by about 0.2 dB.
    double middle = 0.0;
    for (const int note : {55, 58, 61, 64, 67}) {
        middle += leansLeft(note) / 5.0;
    }
    double top = 0.0;
    for (const int note : {97, 100, 103, 106}) {
        top += leansLeft(note) / 4.0;
    }
    INFO("middle " << middle << " dB, top " << top << " dB");
    CHECK(middle > 0.0);
    CHECK(top < -5.0);
}

// --- The board rings
// -------------------------------------------------------------------------------

TEST_CASE("a strike rings the board: the knock") {
    // C8's partials are all above the board's modes, so all its board does is answer the
    // strike's shove: a short, low ring under the note, there without anything added for it.
    const models::PianoConfig config = models::testing::unisonConfig();
    // After it, what's left of the board's sound is its faint answer to the partials still
    // ringing, far above its modes, which follows the string.
    const auto board = boardAlone(config, ec::highestNote, seconds(1.0));
    const auto during = std::span(board).first(seconds(0.002));
    const auto after = std::span(board).subspan(seconds(0.02), seconds(0.03));
    const auto later = std::span(board).subspan(seconds(0.6), seconds(0.1));
    INFO("during " << peak(during) << ", after " << rms(after) << ", later " << rms(later));
    CHECK(peak(during) > 0.0);
    CHECK(rms(after) > 0.0);               // it rings on after the hammer has left
    CHECK(rms(later) < rms(after) / 30.0); // and dies away

    // How long it rings is the board's: one that loses less rings on longer.
    models::PianoConfig ringier = config;
    ringier.soundboard.lossFactor = config.soundboard.lossFactor / 2.0;
    const auto longer = boardAlone(ringier, ec::highestNote, seconds(1.0));
    CHECK(rms(std::span(longer).subspan(seconds(0.02), seconds(0.03))) > 1.25 * rms(after));
}

TEST_CASE("the board rings on after the strings stop, then falls silent") {
    auto piano = models::testing::makeTestPiano(models::testing::unisonConfig());
    const std::array events{ec::noteOn(0, 48, 1.0F), ec::noteOff(seconds(0.1), 48)};
    static_cast<void>(ec::renderOffline(piano, events, seconds(0.2)));
    CHECK_FALSE(models::isSilent(piano.body));
    static_cast<void>(ec::renderOffline(piano, {}, seconds(10.0)));
    CHECK(ec::allSilent(piano));
    CHECK(models::isSilent(piano.body));
}

TEST_CASE("a change of pose fades over without a click") {
    // A4 rings on the grand's board; the board is stood up, so the player hears it from in front
    // instead. The board's sound fades from the grand's to the upright's over `fadeSeconds`,
    // exactly a blend of the two; what's heard of the strings directly stays as it was struck.
    const std::array events{ec::noteOn(0, 69, 1.0F)};
    const models::PianoConfig grand = models::testing::unisonConfig();
    models::PianoConfig standing = grand;
    standing.soundboard.upright = 1;
    auto kept = models::testing::makeTestPiano(grand);
    auto faded = models::testing::makeTestPiano(grand);
    auto sudden = models::testing::makeTestPiano(grand);
    for (auto* piano : {&kept, &faded, &sudden}) {
        static_cast<void>(ec::renderOffline(*piano, events, seconds(0.1)));
    }
    ec::adoptSettings(faded, models::testing::makeTestPiano(standing));
    ec::adoptSettings(sudden, models::testing::makeTestPiano(standing));
    sudden.body.fading = 0;
    const auto before = ec::renderOffline(kept, {}, seconds(0.05));
    const auto after = ec::renderOffline(faded, {}, seconds(0.05));
    const auto at = ec::renderOffline(sudden, {}, seconds(0.05));

    const std::size_t fade = faded.body.fadeLength;
    const double scale = peak(before.left);
    REQUIRE(scale > 0.0);
    for (std::size_t i = 0; i < after.size(); ++i) {
        const float mix = std::min(1.0F, static_cast<float>(i + 1) / static_cast<float>(fade));
        const float blend = before.left[i] + ((at.left[i] - before.left[i]) * mix);
        INFO("sample " << i);
        CHECK_THAT(after.left[i], WithinAbs(blend, 1e-5 * scale));
    }
    // So it moves no faster than either pose's sound, plus the fade's own slope.
    const double slope =
        2.0 * std::max(peak(before.left), peak(at.left)) / static_cast<double>(fade);
    CHECK(maxStep(after.left) <= std::max(maxStep(before.left), maxStep(at.left)) + slope);
}

TEST_CASE("what's heard directly is what's above the board's modes") {
    // A ringing C8 is heard almost entirely directly; the board's modes add a little near its
    // frequency, and the strike's knock, below it, comes only through them.
    const models::PianoConfig config = models::testing::unisonConfig();
    const auto board = boardAlone(config, ec::highestNote, seconds(0.5));
    auto piano = models::testing::makeTestPiano(config);
    const std::array events{ec::noteOn(0, ec::highestNote, 1.0F)};
    const auto out = ec::renderOffline(piano, events, seconds(0.5));
    std::vector<float> both(out.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        both[i] = out.left[i] + out.right[i];
    }
    const auto ringing = [](const std::vector<float>& samples) {
        return rms(std::span(samples).subspan(seconds(0.1), seconds(0.3)));
    };
    CHECK(ringing(board) < ringing(both) / 10.0);
}

namespace {

/// How strongly a piston of a board, a metre square, ringing at `frequency`, reaches the left ear
/// of a player 0.75 m in front of it and 0.55 m above, in a rim `rimDepth` mm deep (none by
/// default): as `makeBoardSound` has it (both faces), over its top face alone, worked out here
/// from the Rayleigh integral.
std::array<double, 2> pistonHeard(double frequency, double rimDepth = 0.0) {
    using std::numbers::pi;
    constexpr std::size_t side = 10;
    models::BoardModes modes;
    modes.frequencies = {frequency};
    modes.upTo = 2.0 * frequency;
    for (std::size_t j = 0; j <= side; ++j) {
        for (std::size_t i = 0; i <= side; ++i) {
            modes.nodes.push_back(
                {.x = static_cast<double>(i) / side, .y = static_cast<double>(j) / side});
        }
    }
    for (std::size_t j = 0; j < side; ++j) {
        for (std::size_t i = 0; i < side; ++i) {
            const std::size_t a = (j * (side + 1)) + i;
            modes.elements.push_back({a, a + 1, a + side + 2, a + side + 1});
        }
    }
    modes.shapes = {std::vector<double>(modes.nodes.size(), 1.0)};
    models::Listener listener;
    listener.head = {.x = 0.5, .y = -0.75, .z = 0.55};
    listener.ears = {models::ListeningPoint{.x = 0.5 - listener.radius, .y = -0.75, .z = 0.55},
                     models::ListeningPoint{.x = 0.5 + listener.radius, .y = -0.75, .z = 0.55}};
    const models::KeyBridges bridges{};
    const auto sound = models::makeBoardSound(&modes, bridges, listener, models::Lid{}, rimDepth,
                                              1.0, 0.0, sampleRate);
    const double both = std::hypot(sound.leftRe.at(0), sound.leftIm.at(0));
    // The top face alone: i omega rho / (2 pi) times the sum of e^(-ikr) / r dA, shaded by the
    // head, per unit of modal velocity, F dt.
    const double k = 2.0 * pi * frequency / models::soundSpeed;
    std::complex<double> reach;
    const auto& ear = listener.ears[0];
    for (std::size_t j = 0; j < side; ++j) {
        for (std::size_t i = 0; i < side; ++i) {
            const double x = (static_cast<double>(i) + 0.5) / side;
            const double y = (static_cast<double>(j) + 0.5) / side;
            const double r = std::sqrt(((x - ear.x) * (x - ear.x)) + ((y - ear.y) * (y - ear.y)) +
                                       (ear.z * ear.z));
            const double hx = x - listener.head.x;
            const double hy = y - listener.head.y;
            const double away = std::sqrt((hx * hx) + (hy * hy) + (0.55 * 0.55));
            reach += std::exp(std::complex<double>{0.0, -k * r}) / r /
                     static_cast<double>(side * side) *
                     models::headShadow(frequency, -hx / away, listener.radius);
        }
    }
    const double top =
        2.0 * pi * frequency * models::airDensity / (2.0 * pi) * std::abs(reach) / sampleRate;
    return {both, top};
}

} // namespace

TEST_CASE("the board's underside cancels its top in the bass, less as the pitch rises") {
    // The underside pushes the air the other way, and its sound reaches the ear round the board's
    // edge (step 7.4). Where the board is small against the wavelength the two nearly cancel, as a
    // dipole's do: a 20 Hz piston is heard at under a fifth of what its top face alone gives (4%),
    // and the cancelling eases as the pitch rises (8% at 80 Hz).
    const auto low = pistonHeard(20.0);
    const auto higher = pistonHeard(80.0);
    INFO("20 Hz: " << low[0] << " of " << low[1] << "; 80 Hz: " << higher[0] << " of "
                   << higher[1]);
    CHECK(low[0] < 0.2 * low[1]);
    CHECK(higher[0] / higher[1] > 1.5 * low[0] / low[1]);
}

TEST_CASE("a deeper rim cancels less of the bass") {
    // The underside's sound goes down the rim and back up before it reaches the ear: the longer
    // way, the less it cancels the top's.
    const auto bare = pistonHeard(40.0);
    const auto rimmed = pistonHeard(40.0, 300.0);
    INFO("bare " << bare[0] << ", rimmed " << rimmed[0] << " of " << bare[1]);
    CHECK(rimmed[0] > 1.5 * bare[0]);
    CHECK(rimmed[0] < bare[1]);
}

// --- The lid (step 8.2)

namespace {

/// A lid flat over a 2 m square board (angle 0), its hinge `height` above it.
models::Lid flatLid(double height) {
    return models::Lid{.open = true,
                       .height = height,
                       .angle = 0.0,
                       .outline = {{.x = 0.0, .y = 0.0},
                                   {.x = 2.0, .y = 0.0},
                                   {.x = 2.0, .y = 2.0},
                                   {.x = 0.0, .y = 2.0}}};
}

/// How loud `note` struck alone is at the bench, both ears' rms over its first half second, with
/// the lid `lid` (0 off, 1 the short stick, 2 the full).
double heardWithLid(int note, std::size_t lid) {
    auto config = models::testing::unisonConfig();
    config.soundboard.lid = lid;
    auto piano = models::testing::makeTestPiano(config);
    const std::array events{ec::noteOn(0, note, 0.8F)};
    const auto out = ec::renderOffline(piano, events, seconds(0.5));
    return std::hypot(rms(out.left), rms(out.right));
}

} // namespace

TEST_CASE("the lid reflects a point of the board from its mirror image") {
    // A flat lid 0.2 m up: the image is 0.4 m up, straight above the point.
    const auto lid = flatLid(0.2);
    const models::ListeningPoint ear{.x = 1.5, .y = 1.0, .z = 0.1};
    const auto way = models::reflectionOf(lid, {.x = 0.5, .y = 1.0}, ear);
    CHECK_THAT(way.length, WithinRel(std::hypot(1.0, 0.4 - 0.1), 1e-12));
    // It meets the lid at its height, two thirds of the way across in x (the image 0.2 above the
    // lid's plane, the ear 0.1 below it).
    CHECK_THAT(way.at.z, WithinRel(0.2, 1e-12));
    CHECK_THAT(way.at.x, WithinRel(0.5 + (2.0 / 3.0), 1e-12));
    // 0.83 m from the nearest edge, deep inside: the reflection is whole at 1 kHz, to the edge's
    // ripple.
    CHECK(way.fresnel > 0.0);
    CHECK_THAT(models::lidReach(way.fresnel, 1000.0), WithinAbs(1.0, 0.1));
}

TEST_CASE("a lid's reflection is half at its edge and fades beyond it") {
    CHECK_THAT(models::lidReach(0.0, 500.0), WithinAbs(0.5, 1e-3));
    CHECK(models::lidReach(-0.2, 2000.0) < 0.1);
    CHECK(models::lidReach(0.2, 2000.0) > 0.9);
    // Long waves pass a reflector by: the same way reflects less as the pitch falls.
    CHECK(models::lidReach(0.05, 50.0) < models::lidReach(0.05, 5000.0));
}

TEST_CASE("an ear above the lid's plane, or no lid open, hears no reflection") {
    const auto lid = flatLid(0.2);
    CHECK(models::reflectionOf(lid, {.x = 1.0, .y = 1.0}, {.x = 1.0, .y = -0.5, .z = 0.5}).length ==
          0.0);
    CHECK(models::reflectionOf(models::Lid{}, {.x = 1.0, .y = 1.0}, {.x = 1.0, .y = 1.0, .z = 0.1})
              .length == 0.0);
    auto upright = models::testing::unisonConfig().soundboard;
    upright.upright = 1;
    const auto layout = models::layOutSoundboard(upright, models::testing::unisonConfig().string);
    CHECK_FALSE(models::lidFor(upright, layout).open);
}

TEST_CASE("from the bench, an open lid makes the treble louder, the full stick more") {
    // On its stick the lid rises over the player's head toward the treble side, and sends back
    // down what the board sends up.
    const double off = heardWithLid(96, 0);
    const double full = heardWithLid(96, 2);
    INFO("C7 off " << off << ", full stick " << full);
    CHECK(full > off);
}
