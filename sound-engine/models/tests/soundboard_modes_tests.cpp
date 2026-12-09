// Tests for the soundboard's modes (step 6.3): each piano's board solved from its description,
// against what's published for real soundboards.

#include <pianolab/models/board_sound.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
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
    // isn't quite clamped, which their model and ours leave out.) Their model gives each rib one
    // height all along it (their appendix C), so this one does too, not scalloped.
    models::SoundboardConfig board = upright().board;
    board.ribEndHeight = board.ribHeight;
    const auto modes = models::solveBoardModes(board, stringsOf(upright()));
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

TEST_CASE("scalloped ribs leave the rim supple: the board rings lower, with more modes") {
    // Step 9.3. Real ribs slope down to about 5 mm over their last 10 to 25 cm (Ege, Boutillon and
    // David, arXiv:1212.2323, appendix C); the same ribs full height to their ends stiffen the rim.
    const models::PianoDesign& grand = models::pianoDesigns[0];
    const auto scalloped = models::solveBoardModes(grand.board, stringsOf(grand));
    models::SoundboardConfig square = grand.board;
    square.ribEndHeight = square.ribHeight;
    const auto full = models::solveBoardModes(square, stringsOf(grand));
    REQUIRE(scalloped.has_value());
    REQUIRE(full.has_value());
    if (!scalloped.has_value() || !full.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    CHECK(scalloped->frequencies[0] < 0.8 * full->frequencies[0]);
    CHECK(modalDensity(*scalloped, 200.0, 1000.0) > modalDensity(*full, 200.0, 1000.0));
    // Below the cutoff, as dense as the measured upright's 0.06 modes/Hz, near enough.
    CHECK(modalDensity(*scalloped, 300.0, 1300.0) >= 0.05);
}

TEST_CASE("a scalloped rib weighs its shape: full along the middle, sloping at the ends") {
    const models::PianoDesign& grand = models::pianoDesigns[0];
    const models::StringConfig strings = stringsOf(grand);
    const auto layout = models::layOutSoundboard(grand.board, strings);
    models::SoundboardConfig square = grand.board;
    square.ribEndHeight = square.ribHeight;
    const auto scalloped = models::boardSize(grand.board, layout, nullptr);
    const auto full = models::boardSize(square, layout, nullptr);
    // Each end loses a triangle's side: half the taper by the height it drops; a rib shorter
    // than its two scallops loses what slopes down from its middle.
    const double mm = 0.001;
    const double drop = (grand.board.ribHeight - grand.board.ribEndHeight) * mm;
    const double taper = grand.board.ribTaper * mm;
    double lost = 0.0;
    for (const models::Rib& rib : layout.ribs) {
        const double each =
            std::min(taper, std::hypot(rib.to.x - rib.from.x, rib.to.y - rib.from.y) / 2.0);
        const double fall = drop * each / taper; // how far the height falls over `each`
        lost += 2.0 * ((fall * each / 2.0) + ((drop - fall) * each));
    }
    const double expected = grand.board.spruceDensity * grand.board.ribWidth * mm * lost;
    CHECK(lost > 0.0);
    CHECK_THAT(full.mass - scalloped.mass, Catch::Matchers::WithinRel(expected, 1e-9));
    CHECK(scalloped.area == full.area);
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

TEST_CASE("a grand's board on its rim rings lower, with modes the rim leads, which lose more") {
    // Miccoli et al. (Appl. Acoust. 2017) measured a grand's board in its rim ringing lower than
    // their clamped model of it (43 Hz against 59), with more modes among its lowest, the rim's
    // and case's, and up to 4 % of critical damping where the free board had 1 % at most.
    const models::PianoDesign& grand = models::pianoDesigns[0];
    models::SoundboardConfig clamped = grand.board;
    clamped.rimThickness = 0.0;
    const auto onRim = models::solveBoardModes(grand.board, stringsOf(grand));
    const auto held = models::solveBoardModes(clamped, stringsOf(grand));
    REQUIRE(onRim.has_value());
    REQUIRE(held.has_value());
    if (!onRim.has_value() || !held.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    CHECK(onRim->frequencies.front() < 0.9 * held->frequencies.front());
    CHECK(modalDensity(*onRim, 0.0, 190.0) > modalDensity(*held, 0.0, 190.0));
    REQUIRE(onRim->rimShares.size() == onRim->frequencies.size());
    CHECK(std::ranges::all_of(held->rimShares, [](double share) { return share == 0.0; }));
    // Some of the lowest are mostly the rim, and lose nearly as fast as it does.
    const auto rimLed = std::ranges::count_if(onRim->rimShares, [](double s) { return s > 0.5; });
    CHECK(rimLed >= 2);
    for (std::size_t m = 0; m < onRim->frequencies.size(); ++m) {
        const double loss = models::modeLoss(grand.board, *onRim, m);
        CHECK(loss >= std::min(grand.board.lossFactor, grand.board.rimLoss));
        CHECK(loss <= std::max(grand.board.lossFactor, grand.board.rimLoss));
        if (onRim->rimShares[m] > 0.5) {
            CHECK(loss > (grand.board.lossFactor + grand.board.rimLoss) / 2.0);
        }
    }
}
