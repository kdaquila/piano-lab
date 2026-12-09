#pragma once

#include <pianolab/fem/plate.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>
#include <vector>

/// What the board's modes (soundboard_modes.cpp) and its give at the bridges
/// (bridge_mobility.cpp) both need of its geometry and its wood. Private to the models library.
namespace pianolab::models::detail {

inline constexpr double metresPerMillimetre = 0.001;
inline constexpr double pascalsPerGigapascal = 1e9;

/// Spruce's shear through its thickness, which the settings leave alone: along the grain (G_LT)
/// and the weak rolling shear across it (G_RT). Chabassier and Duruflé, INRIA RT-0425.
inline constexpr double spruceShearAlongThickness = 0.72e9;
inline constexpr double spruceRollingShear = 0.039e9;

/// The rim's hard maple (USDA Wood Handbook, FPL-GTR-282, 2021: sugar maple, along its grain and
/// across it, tangentially).
inline constexpr double mapleDensity = 705.0;
inline constexpr double mapleAlongGrain = 12.6e9;
inline constexpr double mapleAcrossGrain = 0.82e9;

/// The bridges' beech (Chabassier and Duruflé, INRIA RT-0425).
inline constexpr fem::Wood beech{.density = 750.0,
                                 .alongGrain = 13.7e9,
                                 .acrossGrain = 2.24e9,
                                 .shear = 1.61e9,
                                 .poisson = 0.3,
                                 .shearAlongThickness = 1.06e9,
                                 .shearAcrossThickness = 0.46e9};

/// The board's spruce, from its settings.
inline fem::Wood spruceOf(const SoundboardConfig& board) {
    return {.density = board.spruceDensity,
            .alongGrain = board.spruceAlongGrain * pascalsPerGigapascal,
            .acrossGrain = board.spruceAcrossGrain * pascalsPerGigapascal,
            .shear = board.spruceShear * pascalsPerGigapascal,
            .poisson = board.sprucePoisson,
            .shearAlongThickness = spruceShearAlongThickness,
            .shearAcrossThickness = spruceRollingShear};
}

/// The bending stiffnesses of a plain spruce plate (N m), along the grain (D1), across it (D2),
/// and the two that join them, D1 nu21 + 2 D66 (D3, Boutillon and Ege's D_xy); and its mass per
/// area (kg/m^2).
struct PlainPlate {
    double alongGrain = 0.0;
    double acrossGrain = 0.0;
    double joined = 0.0;
    double mass = 0.0;
};

/// The board's spruce, `h` metres thick, as a plain plate.
inline PlainPlate plainPlate(const SoundboardConfig& board, double h) {
    const fem::Wood wood = spruceOf(board);
    const double nu21 = wood.poisson * wood.acrossGrain / wood.alongGrain;
    const double d = h * h * h / (12.0 * (1.0 - (wood.poisson * nu21)));
    const double twist = wood.shear * h * h * h / 12.0;
    return {.alongGrain = wood.alongGrain * d,
            .acrossGrain = wood.acrossGrain * d,
            .joined = (wood.alongGrain * nu21 * d) + (2.0 * twist),
            .mass = wood.density * h};
}

/// A rib's height (metres) at `fromEnd` metres from its nearer end: `ribEndHeight` there,
/// rising straight to `ribHeight` at `ribTaper` in.
inline double ribHeightAt(const SoundboardConfig& board, double fromEnd) {
    const double full = board.ribHeight * metresPerMillimetre;
    const double end = board.ribEndHeight * metresPerMillimetre;
    const double taper = board.ribTaper * metresPerMillimetre;
    const double share = taper > 0.0 ? std::clamp(fromEnd / taper, 0.0, 1.0) : 1.0;
    return end + ((full - end) * share);
}

/// The side area (square metres) of a rib `length` metres long, scalloped as `ribHeightAt`:
/// its full height along the middle and a trapezium at each end. A rib shorter than its two
/// scallops is two trapezia meeting in the middle, short of the full height.
inline double ribSideArea(const SoundboardConfig& board, double length) {
    const double each = std::min(board.ribTaper * metresPerMillimetre, length / 2.0);
    const double middle = length - (2.0 * each);
    const double end = ribHeightAt(board, 0.0);
    const double top = ribHeightAt(board, each);
    return (middle * ribHeightAt(board, length / 2.0)) + (each * (end + top));
}

/// The board's thickness (metres) at `depth` metres in from its rim, the deepest any part of it
/// lies being `deepest`: `edgeThickness` at the rim, thickening to `thickness` halfway in.
inline double thicknessAt(const SoundboardConfig& board, double depth, double deepest) {
    const double middle = board.thickness * metresPerMillimetre;
    const double edge = board.edgeThickness * metresPerMillimetre;
    const double share = deepest > 0.0 ? std::min(1.0, 2.0 * depth / deepest) : 1.0;
    return edge + ((middle - edge) * share);
}

inline double dot(BoardPoint a, BoardPoint b) noexcept {
    return (a.x * b.x) + (a.y * b.y);
}

/// The distance from a point to a segment, and how far along it (0..1) the nearest point is.
struct Nearest {
    double distance = std::numeric_limits<double>::infinity();
    double along = 0.0;
};

/// The point of segment a-b nearest `p`.
inline Nearest nearestOnSegment(BoardPoint p, BoardPoint a, BoardPoint b) noexcept {
    const BoardPoint ab{.x = b.x - a.x, .y = b.y - a.y};
    const BoardPoint ap{.x = p.x - a.x, .y = p.y - a.y};
    const double length2 = dot(ab, ab);
    const double t = length2 > 0.0 ? std::clamp(dot(ap, ab) / length2, 0.0, 1.0) : 0.0;
    const double dx = ap.x - (t * ab.x);
    const double dy = ap.y - (t * ab.y);
    return {.distance = std::hypot(dx, dy), .along = t};
}

/// The distance from `p` to the closed polygon `outline`'s edge.
inline double distanceToEdge(const std::vector<BoardPoint>& outline, BoardPoint p) noexcept {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < outline.size(); ++i) {
        best = std::min(
            best, nearestOnSegment(p, outline[i], outline[(i + 1) % outline.size()]).distance);
    }
    return best;
}

/// True when `p` is inside the closed polygon `outline` (even-odd rule).
inline bool inside(const std::vector<BoardPoint>& outline, BoardPoint p) noexcept {
    bool in = false;
    const std::size_t n = outline.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + ((p.y - a.y) * (b.x - a.x) / (b.y - a.y))) {
            in = !in;
        }
    }
    return in;
}

/// The area of the quadrilateral `a b c d` (in order round it), m^2.
inline double areaOf(BoardPoint a, BoardPoint b, BoardPoint c, BoardPoint d) noexcept {
    const double twice = ((a.x * b.y) - (b.x * a.y)) + ((b.x * c.y) - (c.x * b.y)) +
                         ((c.x * d.y) - (d.x * c.y)) + ((d.x * a.y) - (a.x * d.y));
    return std::abs(twice) / 2.0;
}

/// The board's edge, from its mesh: the ends and the middle of every element side no other
/// element shares.
inline std::vector<BoardPoint> edgeOf(const BoardModes& modes) {
    std::map<std::pair<std::size_t, std::size_t>, int> sides;
    for (const auto& element : modes.elements) {
        for (std::size_t corner = 0; corner < element.size(); ++corner) {
            const std::size_t a = element.at(corner);
            const std::size_t b = element.at((corner + 1) % element.size());
            ++sides[{std::min(a, b), std::max(a, b)}];
        }
    }
    std::vector<BoardPoint> edge;
    for (const auto& [side, count] : sides) {
        if (count == 1) {
            const BoardPoint a = modes.nodes.at(side.first);
            const BoardPoint b = modes.nodes.at(side.second);
            edge.push_back(a);
            edge.push_back({.x = (a.x + b.x) / 2.0, .y = (a.y + b.y) / 2.0});
        }
    }
    return edge;
}

/// One patch of the board, for the Rayleigh integral: its middle and area.
struct Patch {
    BoardPoint middle;
    double area = 0.0;
};

/// The board's patches, one per element of its mesh.
inline std::vector<Patch> patchesOf(const BoardModes& modes) {
    std::vector<Patch> patches;
    patches.reserve(modes.elements.size());
    for (const auto& element : modes.elements) {
        const BoardPoint a = modes.nodes.at(element[0]);
        const BoardPoint b = modes.nodes.at(element[1]);
        const BoardPoint c = modes.nodes.at(element[2]);
        const BoardPoint d = modes.nodes.at(element[3]);
        patches.push_back(
            {.middle = {.x = (a.x + b.x + c.x + d.x) / 4.0, .y = (a.y + b.y + c.y + d.y) / 4.0},
             .area = areaOf(a, b, c, d)});
    }
    return patches;
}

/// Mode `m`'s mean deflection over element `e`, from its corners.
inline double meanShape(const BoardModes& modes, std::size_t m, std::size_t e) {
    const auto& shape = modes.shapes.at(m);
    const auto& element = modes.elements.at(e);
    return (shape.at(element[0]) + shape.at(element[1]) + shape.at(element[2]) +
            shape.at(element[3])) /
           4.0;
}

} // namespace pianolab::models::detail
