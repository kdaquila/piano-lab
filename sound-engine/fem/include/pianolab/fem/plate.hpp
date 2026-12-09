#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

/// A plate's modes by finite elements (step 6.3): Reissner-Mindlin plate theory (the plate's
/// thickness may be large next to its bending waves, as a soundboard's bridge is), on four-node
/// MITC4 elements (Bathe and Dvorkin, Int. J. Numer. Meth. Eng. 21, 1985), whose assumed shear
/// strains keep a thin plate from locking. Each node moves by its deflection w and its two
/// rotations; the plate's cross-section (layers of wood, each with its own grain) may change from
/// point to point. Knows nothing of pianos.
namespace pianolab::fem {

/// One kind of wood, an orthotropic material: direction 1 along the grain, 2 across it in the
/// plate's plane, 3 through the thickness. Pascals and kg/m^3.
struct Wood {
    double density = 0.0;
    double alongGrain = 0.0;           ///< E1
    double acrossGrain = 0.0;          ///< E2
    double shear = 0.0;                ///< G12, in the plate's plane
    double poisson = 0.0;              ///< nu12
    double shearAlongThickness = 0.0;  ///< G13: shear in the plane holding the grain and thickness
    double shearAcrossThickness = 0.0; ///< G23: rolling shear, across the grain
};

/// A layer of a plate's cross-section: `wood` with its grain at `grainAngle` radians from the x
/// axis, from height `bottom` to `top` (metres).
struct Layer {
    Wood wood;
    double grainAngle = 0.0;
    double bottom = 0.0;
    double top = 0.0;
};

/// A plate's cross-section where it is, in the plate's axes.
struct Section {
    /// Moments from curvatures (N m), (xx, yy, xy) in Voigt order: D11 D12 D16 D22 D26 D66.
    std::array<double, 6> bending{};
    /// Shear forces from shear strains (N/m), (xz, yz): S11 S12 S22.
    std::array<double, 3> shear{};
    double mass = 0.0;          ///< kg/m^2
    double rotaryInertia = 0.0; ///< kg: the mass's second moment through the thickness, per m^2
};

/// The section made of `layers`, stacked in any order. Its bending is taken about the surface that
/// leaves it no stretching (a layered plate free to stretch bends about it), its rotary inertia
/// about its centre of mass, and its shear with the usual 5/6.
[[nodiscard]] Section sectionOf(std::span<const Layer> layers);

/// A point of the plate's plane, in metres.
struct Point {
    double x = 0.0;
    double y = 0.0;
};

/// Which of a node's motions are held: bits, combined.
inline constexpr unsigned holdNone = 0U;
inline constexpr unsigned holdDeflection = 1U << 0U; ///< w = 0
inline constexpr unsigned holdRotationX = 1U << 1U;  ///< the tilt along x (beta_x) is 0
inline constexpr unsigned holdRotationY = 1U << 2U;  ///< likewise along y
/// Clamped: nothing moves.
inline constexpr unsigned holdAll = holdDeflection | holdRotationX | holdRotationY;

/// A beam joining two of the plate's nodes, as a rim glued along a plate's edge: it bends up and
/// down with the plate (Euler-Bernoulli, its slope at each end the plate's tilt along it), twists
/// as the plate's tilt across it changes along it, and carries its mass, lumped at its ends.
struct Beam {
    std::size_t from = 0;
    std::size_t to = 0;
    double bending = 0.0;  ///< EI, N m^2
    double twisting = 0.0; ///< GJ, N m^2
    double mass = 0.0;    ///< kg per metre of the beam
};

/// Springs holding a node toward where it rests, and a mass there.
struct Support {
    std::size_t node = 0;
    double deflection = 0.0; ///< N/m, against w
    /// N m/rad against the plate's tilt about the in-plane direction `axis` (radians from x).
    double tilt = 0.0;
    double axis = 0.0;
    double mass = 0.0; ///< kg, moving with w
};

/// A meshed plate.
struct Plate {
    std::vector<Point> nodes;
    std::vector<unsigned> holds; ///< per node: `hold` bits
    /// Each element's four nodes, counterclockwise. Numbering the nodes row by row along the
    /// mesh's shorter side keeps the stiffness's band narrow.
    std::vector<std::array<std::size_t, 4>> elements;
    /// The cross-section at a point (asked at each element's integration points).
    std::function<Section(Point)> section;
    /// Beams along it. Each should join two nodes of one element, so the band stays as narrow.
    std::vector<Beam> beams;
    /// Springs and masses at its nodes.
    std::vector<Support> supports;
};

/// A plate's modes, lowest first.
struct PlateModes {
    std::vector<double> frequencies; ///< Hz
    /// Each mode's deflection at each node (0 where held), mass-normalised: the mode's kinetic
    /// energy at unit modal velocity is 1/2.
    std::vector<std::vector<double>> shapes;
};

/// The modes of `plate` up to `maxFrequency` Hz, at most `maxModes` of them. Nothing when the
/// plate isn't held enough to stand still (a part free to move without bending), or when `stop`
/// is asked to stop while solving.
[[nodiscard]] std::optional<PlateModes> plateModes(const Plate& plate, double maxFrequency,
                                                   std::size_t maxModes,
                                                   const std::stop_token& stop = {});

} // namespace pianolab::fem
