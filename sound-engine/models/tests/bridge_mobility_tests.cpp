// Tests for each key's bridge point on the board (step 6.4): the board's give there, its
// mobility, against what's been measured on real pianos, and how it follows the board's design.
// What it does to the strings is checked with them (string_tests.cpp, unison_tests.cpp).

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>

namespace {

namespace ec = pianolab::engine_core;
namespace models = pianolab::models;

std::size_t index(int note) {
    return static_cast<std::size_t>(note - ec::lowestNote);
}

/// The size of `bridge`'s mobility averaged over `from` to `to` hertz, every hertz, in s/kg.
double meanMobility(const models::KeyBridge& bridge, int from, int to) {
    double sum = 0.0;
    double count = 0.0;
    for (int hz = from; hz <= to; ++hz) {
        sum += std::abs(models::mobility(bridge, static_cast<double>(hz)));
        count += 1.0;
    }
    return sum / count;
}

/// The real part of `bridge`'s mobility averaged over `from` to `to` hertz, every hertz, in s/kg.
double meanResistance(const models::KeyBridge& bridge, int from, int to) {
    double sum = 0.0;
    double count = 0.0;
    for (int hz = from; hz <= to; ++hz) {
        sum += models::mobility(bridge, static_cast<double>(hz)).real();
        count += 1.0;
    }
    return sum / count;
}

} // namespace

TEST_CASE("the board gives at the bridge as real pianos' boards do") {
    const auto bridges = pianolab::testing::builtInBridges();
    // From the tenor to the treble, between 100 Hz and 1 kHz, about a millisecond per kilogram
    // (s/kg): Wogram measured a grand's bridge at about 1000 kg/s there ("Akustische
    // Untersuchungen an Klavieren", 1981), Ege, Boutillon and Rébillat an upright's at about
    // 800 kg/s ("Vibroacoustics of the piano soundboard", J. Sound Vib. 332, 2013). Within a factor
    // of three.
    for (const int note : {40, 52, 60, 69, 76}) {
        INFO("note " << note);
        const double mean = meanMobility(bridges.at(index(note)), 100, 1000);
        CHECK(mean > 1.0 / 3000.0);
        CHECK(mean < 3.0 / 1000.0);
    }
    // Above its rib cutoff the board is the strips between its ribs, about 200 to 350 kg/s for
    // the board alone at 2.5 kHz, as Ege et al. found an upright's (their eq. 28 with their
    // board, about 230 kg/s); the bridge on it, a beech beam, adds several times that.
    for (const int note : {60, 84, ec::highestNote}) {
        INFO("note " << note);
        models::KeyBridge board = bridges.at(index(note));
        board.bridgeMass = 0.0;
        const double alone = 1.0 / std::abs(models::mobility(board, 2500.0));
        CHECK(alone > 150.0);
        CHECK(alone < 400.0);
        const double withBridge = 1.0 / std::abs(models::mobility(bridges.at(index(note)), 2500.0));
        CHECK(withBridge > 3.0 * alone);
    }
}

TEST_CASE("the board only takes energy from the strings") {
    // A passive structure: the real part of its mobility is never below zero, at any key and any
    // frequency, solved board or not.
    const auto solved = pianolab::testing::builtInBridges();
    const auto unsolved =
        models::keyBridges(models::SoundboardConfig{}, models::StringConfig{}, nullptr);
    for (const auto* bridges : {&solved, &unsolved}) {
        for (std::size_t key = 0; key < ec::keyCount; ++key) {
            // From 20 Hz to 20 kHz, 5% apart.
            for (int step = 0; step < 142; ++step) {
                const double f = 20.0 * std::pow(1.05, step);
                const auto y = models::mobility(bridges->at(key), f);
                INFO("key " << key << ", " << f << " Hz");
                CHECK(std::isfinite(y.real()));
                CHECK(std::isfinite(y.imag()));
                CHECK(y.real() >= 0.0);
            }
        }
    }
}

TEST_CASE("the board's give follows its design and where the strings meet it") {
    const models::SoundboardConfig board;
    const models::StringConfig strings;
    const auto& modes = pianolab::testing::builtInBoard();
    const auto bridges = models::keyBridges(board, strings, &modes);
    const auto at = [](const models::KeyBridges& keys, int note) { return keys.at(index(note)); };

    // Longer strings end elsewhere on the bridge: C4's bridge point moves, and its give with it.
    models::StringConfig longer = strings;
    longer.length = ec::Curve{{ec::lowestNote, 1.2 * ec::curveAt(strings.length, 60)}};
    const auto moved = models::keyBridges(board, longer, &modes);
    CHECK(models::mobility(at(moved, 60), 300.0) != models::mobility(at(bridges, 60), 300.0));

    // A board with no solved modes is the plain plate and its strips: about as giving on
    // average, without the modes' peaks.
    const auto plain = models::keyBridges(board, strings, nullptr);
    const double solvedMean = meanMobility(at(bridges, 60), 100, 1000);
    const double plainMean = meanMobility(at(plain, 60), 100, 1000);
    CHECK(plainMean > solvedMean / 4.0);
    CHECK(plainMean < solvedMean * 4.0);

    // A thicker board is stiffer and heavier: above the modes, where the strips carry it, it gives
    // less (each without solved modes, which would be the board they were solved for).
    models::SoundboardConfig thicker = board;
    thicker.thickness *= 1.5;
    thicker.edgeThickness *= 1.5;
    const auto stiff = models::keyBridges(thicker, strings, nullptr);
    models::KeyBridge stiffBoard = at(stiff, 84);
    models::KeyBridge plainBoard = at(plain, 84);
    stiffBoard.bridgeMass = 0.0;
    plainBoard.bridgeMass = 0.0;
    CHECK(std::abs(models::mobility(stiffBoard, 3000.0)) <
          std::abs(models::mobility(plainBoard, 3000.0)));

    // The loss factor spreads each mode's peak: on average the board takes about as much (the
    // modes' mean is its modes per hertz over four times its mass, whatever their damping), but
    // a more lossy board takes it more evenly, its valleys between the modes raised.
    models::SoundboardConfig lossy = board;
    lossy.lossFactor = 4.0 * board.lossFactor;
    const auto damped = models::keyBridges(lossy, strings, &modes);
    const double lightMean = meanResistance(at(bridges, 60), 100, 1000);
    const double heavyMean = meanResistance(at(damped, 60), 100, 1000);
    CHECK_THAT(heavyMean, Catch::Matchers::WithinRel(lightMean, 0.3));
    double lightLeast = 1.0;
    double heavyLeast = 1.0;
    for (int hz = 300; hz <= 600; ++hz) {
        const auto f = static_cast<double>(hz);
        lightLeast = std::min(lightLeast, models::mobility(at(bridges, 60), f).real());
        heavyLeast = std::min(heavyLeast, models::mobility(at(damped, 60), f).real());
    }
    CHECK(heavyLeast > 2.0 * lightLeast);
}

TEST_CASE("until a new board is solved, the strings end on the one solved") {
    // The board's settings changed (thicker), its modes not yet solved for them: the bridge points
    // are laid out on the board the modes were solved for, not the new design over the old mesh.
    // Its loss factor, which doesn't change the modes, is the new one at once.
    const models::SoundboardConfig board;
    const models::StringConfig strings;
    const auto& modes = pianolab::testing::builtInBoard();
    models::SoundboardConfig changed = board;
    changed.thickness *= 1.5;
    changed.edgeThickness *= 1.5;
    changed.ribs -= 3;
    changed.lossFactor = 2.0 * board.lossFactor;
    const auto solved = models::keyBridges(board, strings, &modes);
    const auto meanwhile = models::keyBridges(changed, strings, &modes);
    for (std::size_t key = 0; key < ec::keyCount; ++key) {
        INFO("key " << key);
        CHECK(meanwhile.at(key).plate == solved.at(key).plate);
        CHECK(meanwhile.at(key).guides.size() == solved.at(key).guides.size());
        CHECK(meanwhile.at(key).modes.size() == solved.at(key).modes.size());
        CHECK(meanwhile.at(key).lossFactor == changed.lossFactor);
    }
}
