// Tests for the soundboard's modes (step 6.3): each piano's board solved from its description,
// against what's published for real soundboards.

#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <stop_token>

namespace {

namespace models = pianolab::models;

/// The strings of `design`'s piano, as its preset sets them.
models::StringConfig stringsOf(const models::PianoDesign& design) {
    models::StringConfig strings;
    strings.length = models::lengthCurve(*design.strings);
    return strings;
}

const models::PianoDesign& upright() {
    return models::pianoDesigns[2];
}

/// Modes per hertz from `from` to `to`.
double modalDensity(const models::BoardModes& modes, double from, double to) {
    const auto count =
        std::ranges::count_if(modes.frequencies, [&](double f) { return f >= from && f < to; });
    return static_cast<double>(count) / (to - from);
}

} // namespace

TEST_CASE("the upright's lowest modes are as its source's clamped model gives them") {
    // Ege, Boutillon and Rébillat (J. Sound Vib. 2013, arXiv:1212.2323, figure 14) solved this
    // board clamped, with three spruces from mediocre to Norway: (1,1) 71 to 84 Hz, (2,1) 109 to
    // 127 Hz, (3,1) 168 to 194 Hz. (The board they measured rings higher, 114 Hz and up: its rim
    // isn't quite clamped, which their model and ours leave out.)
    const auto modes = models::solveBoardModes(upright().board, stringsOf(upright()));
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& modesValue = *modes;
    REQUIRE(modesValue.frequencies.size() > 3);
    CHECK(modesValue.frequencies[0] >= 71.0 * 0.95);
    CHECK(modesValue.frequencies[0] <= 84.0 * 1.05);
    CHECK(modesValue.frequencies[1] >= 109.0 * 0.95);
    CHECK(modesValue.frequencies[1] <= 127.0 * 1.05);
    CHECK(modesValue.frequencies[2] >= 168.0 * 0.95);
    CHECK(modesValue.frequencies[2] <= 194.0 * 1.05);
}

TEST_CASE("each piano's board has about as many modes per hertz as real ones do") {
    // Measured below the rib cutoff: about 0.06 modes/Hz on Ege's upright, a mode every 22 Hz on a
    // baby grand and 25 Hz on another upright (arXiv:1212.2323), so 0.04 to 0.06; taken from
    // 200 Hz, above where the rim's clamping thins them.
    for (const auto& design : models::pianoDesigns) {
        INFO(design.strings->name);
        const auto modes = models::solveBoardModes(design.board, stringsOf(design));
        REQUIRE(modes.has_value());
        if (!modes.has_value()) {
            continue; // never: REQUIRE has stopped the test
        }
        const auto& modesValue = *modes;
        const double density = modalDensity(*modes, 200.0, 1000.0);
        CHECK(density >= 0.03);
        CHECK(density <= 0.07);
        // Every mode up to the cutoff, lowest first.
        CHECK(std::ranges::is_sorted(modesValue.frequencies));
        CHECK(modesValue.upTo == modesValue.cutoff); // real ribs: solved to the cutoff
        CHECK(modesValue.frequencies.back() <= modesValue.upTo);
        REQUIRE(modesValue.shapes.size() == modesValue.frequencies.size());
        CHECK(modesValue.shapes[0].size() == modesValue.nodes.size());
    }
}

TEST_CASE("the rib cutoff is where the ribs' spacing puts it") {
    // Ege and Boutillon (arXiv:1212.3068): about 1.1 kHz for ribs about 13 cm apart.
    CHECK_THAT(models::ribCutoff(upright().board), Catch::Matchers::WithinRel(1150.0, 0.1));
    // Closer ribs trap shorter waves: a higher cutoff, as the square of the spacing.
    models::SoundboardConfig closer = upright().board;
    closer.ribSpacing /= 2.0;
    CHECK_THAT(models::ribCutoff(closer),
               Catch::Matchers::WithinRel(4.0 * models::ribCutoff(upright().board), 1e-9));
}

TEST_CASE("a thicker board rings higher, and the same board alike every time") {
    const auto modes = models::solveBoardModes(upright().board, stringsOf(upright()));
    const auto again = models::solveBoardModes(upright().board, stringsOf(upright()));
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& modesValue = *modes;
    REQUIRE(again.has_value());
    if (!again.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& againValue = *again;
    CHECK(modesValue.frequencies == againValue.frequencies);
    models::SoundboardConfig thicker = upright().board;
    thicker.thickness = thicker.edgeThickness = 10.0;
    const auto stiffer = models::solveBoardModes(thicker, stringsOf(upright()));
    REQUIRE(stiffer.has_value());
    if (!stiffer.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& stifferValue = *stiffer;
    CHECK(stifferValue.frequencies[0] > modesValue.frequencies[0]);
}

TEST_CASE("a board with closer ribs is solved as high as piano-lab solves, no higher") {
    models::SoundboardConfig closer = upright().board;
    closer.ribSpacing = 60.0; // a rib cutoff of about 5 kHz
    const auto modes = models::solveBoardModes(closer, stringsOf(upright()));
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& modesValue = *modes;
    CHECK(modesValue.cutoff > models::highestSolved);
    CHECK(modesValue.upTo == models::highestSolved);
    REQUIRE_FALSE(modesValue.frequencies.empty());
    CHECK(modesValue.frequencies.back() <= models::highestSolved);
}

TEST_CASE("a solve asked to stop gives nothing") {
    std::stop_source stop;
    stop.request_stop();
    CHECK_FALSE(models::solveBoardModes(upright().board, stringsOf(upright()), stop.get_token())
                    .has_value());
}

TEST_CASE("a board whose outline crosses itself isn't solved") {
    models::SoundboardConfig crossed = models::concertGrandBoard;
    crossed.bendY = -1000.0;
    CHECK_FALSE(models::solveBoardModes(crossed, models::StringConfig{}).has_value());
}
