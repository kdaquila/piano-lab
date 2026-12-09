// Tests for the plate's modes (step 6.3), against plate theory where it has exact answers.

#include <pianolab/fem/plate.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace {

namespace fem = pianolab::fem;
using Catch::Matchers::WithinRel;

/// Spruce, as Chabassier and Duruflé give it (INRIA RT-0425).
constexpr fem::Wood spruce{.density = 390.0,
                           .alongGrain = 11.6e9,
                           .acrossGrain = 0.9e9,
                           .shear = 0.75e9,
                           .poisson = 0.37,
                           .shearAlongThickness = 0.72e9,
                           .shearAcrossThickness = 0.039e9};

/// An isotropic material, as wood with the same stiffness every way.
fem::Wood isotropic(double e, double nu, double density) {
    const double g = e / (2.0 * (1.0 + nu));
    return {.density = density,
            .alongGrain = e,
            .acrossGrain = e,
            .shear = g,
            .poisson = nu,
            .shearAlongThickness = g,
            .shearAcrossThickness = g};
}

/// A rectangle `a` by `b` meshed `nx` by `ny`, every edge node holding `edge`, or for a simply
/// supported edge only the rotation along it (so `edge` is ignored then).
fem::Plate rectangle(double a, double b, std::size_t nx, std::size_t ny, bool clamped,
                     fem::Section section) {
    fem::Plate plate;
    for (std::size_t j = 0; j <= ny; ++j) {
        for (std::size_t i = 0; i <= nx; ++i) {
            plate.nodes.push_back({.x = a * static_cast<double>(i) / static_cast<double>(nx),
                                   .y = b * static_cast<double>(j) / static_cast<double>(ny)});
            unsigned hold = fem::holdNone;
            const bool xEdge = i == 0 || i == nx; // an edge along y
            const bool yEdge = j == 0 || j == ny; // an edge along x
            if (clamped && (xEdge || yEdge)) {
                hold = fem::holdAll;
            } else {
                // Simply supported, "hard": no deflection, and no turning along the edge.
                if (xEdge) {
                    hold |= fem::holdDeflection | fem::holdRotationY;
                }
                if (yEdge) {
                    hold |= fem::holdDeflection | fem::holdRotationX;
                }
            }
            plate.holds.push_back(hold);
        }
    }
    for (std::size_t j = 0; j < ny; ++j) {
        for (std::size_t i = 0; i < nx; ++i) {
            const std::size_t n0 = (j * (nx + 1)) + i;
            plate.elements.push_back({n0, n0 + 1, n0 + nx + 2, n0 + nx + 1});
        }
    }
    plate.section = [section](fem::Point) { return section; };
    return plate;
}

} // namespace

TEST_CASE("a layer of wood bends as plate theory says, wherever it sits") {
    const fem::Wood steel = isotropic(200e9, 0.3, 7800.0);
    const double h = 0.01;
    const double expected = 200e9 * h * h * h / (12.0 * (1.0 - (0.3 * 0.3)));
    for (const double bottom : {-h / 2.0, 0.0, 0.3}) {
        const std::array layers{
            fem::Layer{.wood = steel, .grainAngle = 0.0, .bottom = bottom, .top = bottom + h}};
        const fem::Section s = fem::sectionOf(layers);
        CHECK_THAT(s.bending[0], WithinRel(expected, 1e-9));
        CHECK_THAT(s.bending[3], WithinRel(expected, 1e-9));
        CHECK_THAT(s.mass, WithinRel(7800.0 * h, 1e-12));
        CHECK_THAT(s.rotaryInertia, WithinRel(7800.0 * h * h * h / 12.0, 1e-9));
    }
    // Split in two layers, it's the same plate.
    const std::array split{
        fem::Layer{.wood = steel, .grainAngle = 0.0, .bottom = 0.0, .top = 0.004},
        fem::Layer{.wood = steel, .grainAngle = 0.0, .bottom = 0.004, .top = h}};
    CHECK_THAT(fem::sectionOf(split).bending[0], WithinRel(expected, 1e-9));
}

TEST_CASE("a layer turned a right angle swaps its stiffness along and across") {
    const std::array along{
        fem::Layer{.wood = spruce, .grainAngle = 0.0, .bottom = 0.0, .top = 0.008}};
    const std::array across{fem::Layer{
        .wood = spruce, .grainAngle = std::numbers::pi / 2.0, .bottom = 0.0, .top = 0.008}};
    const fem::Section a = fem::sectionOf(along);
    const fem::Section c = fem::sectionOf(across);
    CHECK_THAT(c.bending[0], WithinRel(a.bending[3], 1e-9));
    CHECK_THAT(c.bending[3], WithinRel(a.bending[0], 1e-9));
    CHECK_THAT(c.shear[0], WithinRel(a.shear[2], 1e-9));
    CHECK(std::abs(c.bending[2]) < 1e-6 * a.bending[0]);
}

TEST_CASE("a simply supported spruce plate's modes are as plate theory gives them") {
    // Kirchhoff's exact modes for a simply supported orthotropic rectangle (Leissa, Vibration of
    // Plates, NASA SP-160, 1969): omega_mn^2 = pi^4 / (rho h) [D11 (m/a)^4
    // + 2 (D12 + 2 D66) (m/a)^2 (n/b)^2 + D22 (n/b)^4]. Kirchhoff ignores shear through the
    // thickness, which spruce's weak rolling shear makes count, so here the wood is made stiff in
    // shear: that's the thin limit, where an element that locks would fail.
    const double a = 1.0;
    const double b = 0.7;
    const double h = 0.006;
    fem::Wood stiffInShear = spruce;
    stiffInShear.shearAlongThickness = stiffInShear.shearAcrossThickness = 1e12;
    const std::array layers{
        fem::Layer{.wood = stiffInShear, .grainAngle = 0.0, .bottom = 0.0, .top = h}};
    const fem::Section section = fem::sectionOf(layers);
    const auto modes = fem::plateModes(rectangle(a, b, 50, 35, false, section), 400.0, 100);
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& modesValue = *modes;

    const auto& d = section.bending;
    std::vector<double> exact;
    for (int m = 1; m <= 12; ++m) {
        for (int n = 1; n <= 12; ++n) {
            const double p = m / a;
            const double q = n / b;
            const double w2 =
                std::pow(std::numbers::pi, 4) / section.mass *
                ((d[0] * p * p * p * p) + (2.0 * (d[1] + (2.0 * d[5])) * p * p * q * q) +
                 (d[3] * q * q * q * q));
            const double f = std::sqrt(w2) / (2.0 * std::numbers::pi);
            if (f <= 400.0) {
                exact.push_back(f);
            }
        }
    }
    std::ranges::sort(exact);
    REQUIRE(modesValue.frequencies.size() == exact.size());
    for (std::size_t i = 0; i < exact.size(); ++i) {
        INFO("mode " << i);
        CHECK_THAT(modesValue.frequencies[i], WithinRel(exact[i], 0.02));
    }
}

TEST_CASE("a clamped square plate's lowest mode is as plate theory gives it") {
    // A clamped isotropic square: omega a^2 sqrt(rho h / D) = 35.985 (Leissa, NASA SP-160).
    const double a = 0.8;
    const double h = 0.005;
    const fem::Wood steel = isotropic(200e9, 0.3, 7800.0);
    const std::array layers{fem::Layer{.wood = steel, .grainAngle = 0.0, .bottom = 0.0, .top = h}};
    const fem::Section section = fem::sectionOf(layers);
    const auto modes = fem::plateModes(rectangle(a, a, 40, 40, true, section), 1e9, 1);
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const auto& modesValue = *modes;
    REQUIRE(modesValue.frequencies.size() == 1);
    const double exact =
        35.985 / (a * a) * std::sqrt(section.bending[0] / section.mass) / (2.0 * std::numbers::pi);
    CHECK_THAT(modesValue.frequencies[0], WithinRel(exact, 0.01));
}

TEST_CASE("a plate held nowhere has no modes to give") {
    const std::array layers{
        fem::Layer{.wood = spruce, .grainAngle = 0.0, .bottom = 0.0, .top = 0.008}};
    fem::Plate plate = rectangle(1.0, 1.0, 4, 4, false, fem::sectionOf(layers));
    std::ranges::fill(plate.holds, fem::holdNone);
    CHECK_FALSE(fem::plateModes(plate, 100.0, 10).has_value());
}

TEST_CASE("beams along a plate's edges bend as beam theory says, with the plate") {
    // A strip 1.2 m long, simply supported at its ends, with a beam glued along each long edge.
    // The strip is thin and narrow, so the beams carry nearly all the stiffness:
    // omega_n = (n pi / L)^2 sqrt(EI / m) over both beams (and the strip's mass).
    const double length = 1.2;
    const double width = 0.05;
    const std::size_t parts = 60;
    const std::array layers{
        fem::Layer{.wood = spruce, .grainAngle = 0.0, .bottom = 0.0, .top = 0.001}};
    const fem::Section section = fem::sectionOf(layers);
    fem::Plate plate = rectangle(length, width, parts, 1, false, section);
    for (std::size_t j = 0; j <= 1; ++j) {
        for (std::size_t i = 0; i <= parts; ++i) {
            const std::size_t node = (j * (parts + 1)) + i;
            plate.holds[node] = (i == 0 || i == parts) ? fem::holdDeflection : fem::holdNone;
            if (i < parts) {
                plate.beams.push_back(
                    {.from = node, .to = node + 1, .bending = 2000.0, .mass = 10.0});
            }
        }
    }
    const auto modes = fem::plateModes(plate, 1e9, 4);
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    const double mass = (2.0 * 10.0) + (section.mass * width);
    const auto exact = [&](int n) {
        const double k = n * std::numbers::pi / length;
        return k * k * std::sqrt(2.0 * 2000.0 / mass) / (2.0 * std::numbers::pi);
    };
    // The two beams bend together, or against each other twisting the strip a little.
    CHECK_THAT(modes->frequencies[0], WithinRel(exact(1), 0.01));
    CHECK_THAT(modes->frequencies[1], WithinRel(exact(1), 0.02));
    CHECK_THAT(modes->frequencies[2], WithinRel(exact(2), 0.02));
}

TEST_CASE("a support's springs and mass hold its node") {
    // One element with no stiffness or mass of its own: only node 0 moves, on its support.
    fem::Plate plate = rectangle(0.1, 0.1, 1, 1, false, fem::Section{});
    std::ranges::fill(plate.holds, fem::holdAll);
    plate.holds[0] = fem::holdRotationX | fem::holdRotationY;
    plate.supports.push_back({.node = 0, .deflection = 4.0e4, .mass = 0.25});
    const auto modes = fem::plateModes(plate, 1e9, 2);
    REQUIRE(modes.has_value());
    if (!modes.has_value()) {
        return; // never: REQUIRE has stopped the test
    }
    REQUIRE(modes->frequencies.size() == 1);
    CHECK_THAT(modes->frequencies[0],
               WithinRel(std::sqrt(4.0e4 / 0.25) / (2.0 * std::numbers::pi), 1e-9));
}
