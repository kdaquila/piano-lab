#include "harness.hpp"

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/engine_core/note_event.hpp>
#include <pianolab/engine_core/render_offline.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/piano_key.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/sympathy.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstddef>
#include <type_traits>
#include <variant>
#include <vector>

// Sympathetic strings (step 6.6): the board carrying one key's strings' motion to another's.

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;
using Catch::Matchers::WithinRel;
using models::testing::sampleRate;

namespace {

std::size_t seconds(double s) {
    return static_cast<std::size_t>(s * sampleRate);
}

/// How loud key `note`'s strings are (`StringState::loudness`).
template <typename Keyboard> double loudness(const Keyboard& keyboard, int note) {
    const auto& key = keyboard.keys[static_cast<std::size_t>(note - ec::lowestNote)];
    if constexpr (std::is_same_v<std::decay_t<decltype(key)>, models::StringKey>) {
        return key.state.loudness;
    } else {
        return std::get<models::StringKey>(key).state.loudness;
    }
}

/// Every damper down but the ones keys lift: no key's strings are free unless it's held.
models::PianoConfig allDamped() {
    auto config = models::testing::unisonConfig();
    config.string.highestDamper = ec::highestNote;
    return config;
}

/// How loud `listener` is after C5 is struck and let go, with the pedal down or up.
double afterC5(int listener, bool pedal) {
    auto piano = models::testing::makeTestPiano(allDamped());
    const std::vector<ec::TimedEvent> events{ec::sustainPedal(0, pedal), ec::noteOn(0, 72, 1.0F),
                                             ec::noteOff(seconds(0.1), 72)};
    static_cast<void>(ec::renderOffline(piano, events, seconds(1.0)));
    return loudness(piano, listener);
}

} // namespace

TEST_CASE("with the pedal down, a struck note's octave below rings along; with it up, not") {
    const double down = afterC5(60, true);
    const double up = afterC5(60, false);
    CHECK(down > 0.0);
    CHECK(up == 0.0);
}

TEST_CASE("a free string answers a partial it shares far more than one it doesn't") {
    // C4's second partial is C5; C#4's partials fall between C5's.
    CHECK(afterC5(60, true) > 10.0 * afterC5(61, true));
}

TEST_CASE("a held key alone rings as it would on a board that moves no strings") {
    // Its own push on the board comes back to it only as the decay and pitch it already has: the
    // board carries only what the other keys push. (The same to rounding.)
    for (const int note : {40, 69, 95}) {
        const std::vector<ec::TimedEvent> events{ec::noteOn(0, note, 1.0F)};
        auto p = models::testing::makeTestPiano(allDamped());
        auto q = models::testing::makeTestKeyboard(allDamped());
        static_cast<void>(ec::renderOffline(p, events, seconds(2.0)));
        static_cast<void>(ec::renderOffline(q, events, seconds(2.0)));
        INFO("note " << note);
        CHECK_THAT(loudness(p, note), WithinRel(loudness(q, note), 1e-4));
    }
}

TEST_CASE("with the pedal down, held strings ringing together still die away") {
    // The strings and the board lose energy together: what the board carries between them never
    // makes them grow (a chord, its neighbours and the bass all free).
    auto piano = models::testing::makeTestPiano(models::testing::unisonConfig());
    std::vector<ec::TimedEvent> events{ec::sustainPedal(0, true)};
    for (const int note : {31, 32, 33, 34, 48, 55, 60, 64, 67, 72, 84}) {
        events.push_back(ec::noteOn(0, note, 1.0F));
    }
    const auto total = [&piano] {
        double sum = 0.0;
        for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
            sum += loudness(piano, note);
        }
        return sum;
    };
    static_cast<void>(ec::renderOffline(piano, events, seconds(1.0)));
    const double early = total();
    double last = early;
    for (int second = 2; second <= 6; ++second) {
        static_cast<void>(ec::renderOffline(piano, {}, seconds(1.0)));
        const double now = total();
        INFO("second " << second);
        CHECK(std::isfinite(now));
        CHECK(now < last);
        last = now;
    }
    CHECK(last < early / 2.0);
}

TEST_CASE("every pair of partials near each other fits, with room to spare") {
    // Past `maxCouplings` the highest partials would silently lose theirs.
    const auto piano = models::testing::makeTestPiano(models::testing::unisonConfig());
    const std::size_t used = piano.body.sympathy.first.back();
    INFO("couplings " << used);
    CHECK(used > 0);
    CHECK(used < models::maxCouplings / 2);
}

TEST_CASE("only partials near a board mode ring as one with it") {
    const auto config = models::testing::unisonConfig();
    const auto& bridges = pianolab::testing::builtInBridges();
    std::size_t one = 0;
    std::size_t all = 0;
    for (int note = ec::lowestNote; note <= ec::highestNote; ++note) {
        const auto& bridge = bridges.at(static_cast<std::size_t>(note - ec::lowestNote));
        const double pitch = 440.0 * std::exp2((note - 69) / 12.0);
        for (int number = 1; number <= 64; ++number) {
            const auto partial = models::unison(config.string, note, pitch, number, bridge);
            if (partial.sharedFrequency >= models::sympathyTop) {
                break;
            }
            ++all;
            if (partial.ringsWithBoard) {
                ++one;
                // Above the solved modes, the board is statistical: no mode to ring with.
                CHECK(partial.sharedFrequency < bridge.upTo);
            }
        }
    }
    CHECK(one > 0);
    CHECK(one < all / 4);
}

TEST_CASE("without the pedal, the top strings, which have no dampers, ring along") {
    // C5's partials reach the undamped top: E7's fundamental is near C5's fifth partial.
    auto piano = models::testing::makeTestPiano(models::testing::unisonConfig());
    const std::vector<ec::TimedEvent> events{ec::noteOn(0, 72, 1.0F),
                                             ec::noteOff(seconds(0.1), 72)};
    static_cast<void>(ec::renderOffline(piano, events, seconds(1.0)));
    double top = 0.0;
    for (int note = 91; note <= ec::highestNote; ++note) {
        top += loudness(piano, note);
    }
    CHECK(top > 0.0);
    CHECK(loudness(piano, 60) == 0.0);
}
