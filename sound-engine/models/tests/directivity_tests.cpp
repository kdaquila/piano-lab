// Where the piano's sound goes (step 8.3): the board, round its rim and off its lid, far from it.

#include <pianolab/models/directivity.hpp>
#include <pianolab/models/hearing.hpp>
#include <pianolab/models/key_hearing.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/testing/board.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace models = pianolab::models;

namespace {

/// The built-in board's directivity with its lid set to `lid` (0 off, 2 the full stick).
models::Directivity builtIn(std::size_t lid) {
    models::SoundboardConfig board;
    board.lid = lid;
    const auto layout = models::layOutSoundboard(board, models::StringConfig{});
    return models::directivityOf(pianolab::testing::builtInBoard(), models::lidFor(board, layout),
                                 board.rimDepth);
}

/// The built-in board's directivity without its lid and with it on the full stick, worked out once.
const models::Directivity& lidOff() {
    static const models::Directivity d = builtIn(0);
    return d;
}
const models::Directivity& lidOpen() {
    static const models::Directivity d = builtIn(2);
    return d;
}

std::size_t bandAt(double hertz) {
    const auto at = std::ranges::find(models::directivityBands, hertz);
    REQUIRE(at != models::directivityBands.end());
    return static_cast<std::size_t>(at - models::directivityBands.begin());
}

/// The mean index, dB, of band `band` over the directions within `spread` degrees of `azimuth`
/// round and between `low` and `high` degrees up.
double meanIndex(const models::Directivity& d, std::size_t band, double azimuth, double spread,
                 double low, double high) {
    double sum = 0.0;
    int count = 0;
    for (std::size_t e = 0; e < d.elevations.size(); ++e) {
        if (d.elevations[e] < low || d.elevations[e] > high) {
            continue;
        }
        for (std::size_t a = 0; a < d.azimuths.size(); ++a) {
            const double off = std::abs(std::remainder(d.azimuths[a] - azimuth, 360.0));
            if (off <= spread) {
                sum += d.index.at(band).at((e * d.azimuths.size()) + a);
                ++count;
            }
        }
    }
    REQUIRE(count > 0);
    return sum / count;
}

/// The most the lid changes band `band`'s index in any direction, dB.
double mostChange(std::size_t band) {
    double most = 0.0;
    for (std::size_t d = 0; d < lidOff().index.at(band).size(); ++d) {
        most = std::max(most,
                        std::abs(lidOpen().index.at(band).at(d) - lidOff().index.at(band).at(d)));
    }
    return most;
}

} // namespace

// One test case, its sections sharing the two worked-out directivities.
TEST_CASE("Where the board's sound goes, with its lid off and open") {
    SECTION("The open lid throws the treble out to the treble side") {
        for (const double hertz : {4000.0, 8000.0}) {
            const std::size_t band = bandAt(hertz);
            // Azimuth 0 points along the keyboard to the treble, where the lid opens.
            const double out = meanIndex(lidOpen(), band, 0.0, 30.0, -20.0, 20.0);
            const double back = meanIndex(lidOpen(), band, 180.0, 30.0, -20.0, 20.0);
            CHECK(out > back + 1.5);
            // Without the lid the board alone sends it no more one way than the other.
            CHECK(std::abs(meanIndex(lidOff(), band, 0.0, 30.0, -20.0, 20.0) -
                           meanIndex(lidOff(), band, 180.0, 30.0, -20.0, 20.0)) < 0.5);
        }
    }

    SECTION("The open lid shades the treble going straight up") {
        const std::size_t band = bandAt(4000.0);
        CHECK(meanIndex(lidOpen(), band, 0.0, 180.0, 81.0, 81.0) <
              meanIndex(lidOff(), band, 0.0, 180.0, 81.0, 81.0) - 3.0);
    }

    SECTION("The bass goes about equally everywhere, lid or no lid") {
        const std::size_t band = bandAt(63.0);
        for (const auto* d : {&lidOff(), &lidOpen()}) {
            const auto [low, high] = std::ranges::minmax(d->index.at(band));
            CHECK(high - low < 8.0); // within about 4 dB of its average everywhere
        }
    }

    SECTION("Summed over every direction, the power is the board's own, worked out apart") {
        // Above its modes each patch of the board, alone at 1 m/s, radiates from each face as a
        // small piston in a baffle: rho c k^2 A^2 / (2 pi). With no lid, the far field summed
        // over the sphere must give the same.
        const auto& modes = pianolab::testing::builtInBoard();
        double areas = 0.0;
        for (const auto& element : modes.elements) {
            double twice = 0.0;
            for (std::size_t c = 0; c < element.size(); ++c) {
                const auto a = modes.nodes.at(element.at(c));
                const auto b = modes.nodes.at(element.at((c + 1) % element.size()));
                twice += (a.x * b.y) - (b.x * a.y);
            }
            areas += (twice / 2.0) * (twice / 2.0);
        }
        for (const double hertz : {4000.0, 8000.0}) {
            REQUIRE(hertz > modes.upTo);
            const double k = 2.0 * std::numbers::pi * hertz / models::soundSpeed;
            const double expected = 2.0 * models::airDensity * models::soundSpeed * k * k * areas /
                                    (2.0 * std::numbers::pi);
            CHECK(std::abs(10.0 * std::log10(lidOff().power.at(bandAt(hertz)) / expected)) < 0.2);
        }
    }

    SECTION("The lid sends the sound elsewhere but keeps its power") {
        for (std::size_t b = 0; b < models::directivityBands.size(); ++b) {
            CAPTURE(models::directivityBands.at(b));
            REQUIRE(lidOff().power.at(b) > 0.0);
            CHECK(std::abs(10.0 * std::log10(lidOpen().power.at(b) / lidOff().power.at(b))) < 1.5);
        }
    }

    SECTION("The lid turns the bass less than the treble") {
        CHECK(mostChange(bandAt(63.0)) < mostChange(bandAt(4000.0)) / 2.0);
    }

    SECTION("Without its lid the board sends as much up as down") {
        // Its two faces are alike: each way up has its mirror down.
        const auto& d = lidOff();
        const std::size_t n = d.azimuths.size();
        const std::size_t rows = d.elevations.size();
        for (std::size_t b = 0; b < models::directivityBands.size(); ++b) {
            for (std::size_t e = 0; e < rows / 2; ++e) {
                REQUIRE(d.elevations[e] == -d.elevations[rows - 1 - e]);
                for (std::size_t a = 0; a < n; ++a) {
                    CHECK(std::abs(d.index[b][(e * n) + a] - d.index[b][((rows - 1 - e) * n) + a]) <
                          0.01);
                }
            }
        }
    }
}
