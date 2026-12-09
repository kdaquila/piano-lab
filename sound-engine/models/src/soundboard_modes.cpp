#include "board_geometry.hpp"

#include <pianolab/fem/plate.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace pianolab::models {

namespace {

using detail::beech;
using detail::distanceToEdge;
using detail::dot;
using detail::inside;
using detail::metresPerMillimetre;
using detail::Nearest;
using detail::nearestOnSegment;
using detail::plainPlate;
using detail::PlainPlate;
using detail::ribHeightAt;
using detail::spruceOf;
using detail::thicknessAt;

/// Elements per bending wavelength at the highest frequency solved, across the grain (the
/// shortest waves).
constexpr double elementsPerWavelength = 8.0;

/// The most modes solved, whatever the board.
constexpr std::size_t mostModes = 3000;

/// A bridge: the polyline through its keys' bridge points that lie on the board.
struct Bridge {
    std::vector<BoardPoint> points;
    double height = 0.0;
};

/// Where `p` is on a bridge: the bridge's height there and its direction (radians), if it is.
struct OnBridge {
    double height = 0.0;
    double angle = 0.0;
};

std::optional<OnBridge> onBridge(const std::vector<Bridge>& bridges, double halfWidth,
                                 BoardPoint p) {
    std::optional<OnBridge> found;
    double best = halfWidth;
    for (const Bridge& bridge : bridges) {
        for (std::size_t i = 0; i + 1 < bridge.points.size(); ++i) {
            const BoardPoint a = bridge.points[i];
            const BoardPoint b = bridge.points[i + 1];
            const Nearest near = nearestOnSegment(p, a, b);
            if (near.distance <= best) {
                best = near.distance;
                found =
                    OnBridge{.height = bridge.height, .angle = std::atan2(b.y - a.y, b.x - a.x)};
            }
        }
    }
    return found;
}

/// One rib, in the ribs' own frame: across them at `across`, from `from` to `to` along them.
struct RibSpan {
    double across = 0.0;
    double from = 0.0;
    double to = 0.0;
};

/// The outline's direction (radians from x) nearest `p`.
double outlineAngleAt(const std::vector<BoardPoint>& outline, BoardPoint p) {
    double best = std::numeric_limits<double>::infinity();
    double angle = 0.0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[(i + 1) % outline.size()];
        const Nearest near = nearestOnSegment(p, a, b);
        if (near.distance < best) {
            best = near.distance;
            angle = std::atan2(b.y - a.y, b.x - a.x);
        }
    }
    return angle;
}

/// The rim (step 9.4), on the mesh's edge nodes: a beam along the mesh's edge, which steps where
/// the outline slants, so each step bends and weighs for the stretch of outline it stands for;
/// a spring at each edge node against the board's edge tilting across the rim, the rim's wall
/// bending outward; and three legs, held still: at the front edge's two corners and the tail.

std::vector<double> addRim(const SoundboardConfig& board, const std::vector<BoardPoint>& outline,
            const std::vector<double>& uLines,
            const std::vector<double>& vLines, const std::vector<bool>& kept,
            const std::vector<std::size_t>& nodeAt, fem::Plate& plate) {
    const double width = board.rimThickness * metresPerMillimetre;
    const double height = board.rimDepth * metresPerMillimetre;
    double perimeter = 0.0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[(i + 1) % outline.size()];
        perimeter += std::hypot(b.x - a.x, b.y - a.y);
    }
    const double bending = detail::mapleAlongGrain * width * height * height * height / 12.0;
    const double mass =
        (detail::mapleDensity * width * height) + (board.plateMass / std::max(perimeter, 1e-9));
    // The wall, a cantilever from its foot: M = (E t^3 / 12 h) theta, per metre of rim.
    const double tilt = detail::mapleAcrossGrain * width * width * width / (12.0 * height);

    const std::size_t nu = uLines.size();
    const std::size_t nv = vLines.size();
    const auto keptAt = [&](std::ptrdiff_t i, std::ptrdiff_t j) {
        if (i < 0 || j < 0 || i >= static_cast<std::ptrdiff_t>(nu) - 1 ||
            j >= static_cast<std::ptrdiff_t>(nv) - 1) {
            return false;
        }
        return static_cast<bool>(
            kept[(static_cast<std::size_t>(j) * (nu - 1)) + static_cast<std::size_t>(i)]);
    };
    const auto node = [&](std::size_t i, std::size_t j) { return nodeAt[(j * nu) + i]; };
    std::vector<double> share(plate.nodes.size(), 0.0); // the outline each edge node stands for
    std::vector<double> carried(plate.nodes.size(), 0.0); // the rim's mass at each
    const auto addEdge = [&](std::size_t from, std::size_t to) {
        const fem::Point a = plate.nodes[from];
        const fem::Point b = plate.nodes[to];
        const double length = std::hypot(b.x - a.x, b.y - a.y);
        const double angle =
            outlineAngleAt(outline, {.x = (a.x + b.x) / 2.0, .y = (a.y + b.y) / 2.0});
        // How far along the outline this step goes, c of its length. Where the outline slants,
        // the rim bending along it bends one step and twists the next: a step stiff alike both
        // ways, EI / c, holds the energy of the stretch of rim it stands for (a riser across the
        // outline, standing for none, only joins its neighbours, stiffly).
        const double c = std::max(
            std::abs(((b.x - a.x) * std::cos(angle)) + ((b.y - a.y) * std::sin(angle))) / length,
            0.3);
        plate.beams.push_back({.from = from,
                               .to = to,
                               .bending = bending / c,
                               .twisting = bending / c,
                               .mass = mass * c});
        share[from] += c * length / 2.0;
        share[to] += c * length / 2.0;
        carried[from] += mass * c * length / 2.0;
        carried[to] += mass * c * length / 2.0;
    };
    for (std::size_t j = 0; j + 1 < nv; ++j) {
        for (std::size_t i = 0; i + 1 < nu; ++i) {
            const auto si = static_cast<std::ptrdiff_t>(i);
            const auto sj = static_cast<std::ptrdiff_t>(j);
            if (!keptAt(si, sj)) {
                continue;
            }
            if (!keptAt(si, sj - 1)) {
                addEdge(node(i, j), node(i + 1, j));
            }
            if (!keptAt(si, sj + 1)) {
                addEdge(node(i, j + 1), node(i + 1, j + 1));
            }
            if (!keptAt(si - 1, sj)) {
                addEdge(node(i, j), node(i, j + 1));
            }
            if (!keptAt(si + 1, sj)) {
                addEdge(node(i + 1, j), node(i + 1, j + 1));
            }
        }
    }
    for (std::size_t n = 0; n < plate.nodes.size(); ++n) {
        if (share[n] > 0.0) {
            plate.holds[n] = fem::holdNone;
            plate.supports.push_back(
                {.node = n,
                 .tilt = tilt * share[n],
                 .axis = outlineAngleAt(outline, {.x = plate.nodes[n].x, .y = plate.nodes[n].y})});
        }
    }
    // The legs: the edge nodes nearest the front edge's corners and the tail.
    BoardPoint tail = outline.front();
    for (const BoardPoint& p : outline) {
        if (p.y > tail.y) {
            tail = p;
        }
    }
    for (const BoardPoint leg : {outline.front(), BoardPoint{.x = board.width * metresPerMillimetre,
                                                             .y = 0.0},
                                 tail}) {
        std::size_t nearest = 0;
        double best = std::numeric_limits<double>::infinity();
        for (std::size_t n = 0; n < plate.nodes.size(); ++n) {
            const double d = std::hypot(plate.nodes[n].x - leg.x, plate.nodes[n].y - leg.y);
            if (share[n] > 0.0 && d < best) {
                best = d;
                nearest = n;
            }
        }
        plate.holds[nearest] |= fem::holdDeflection;
    }
    return carried;
}

} // namespace

double modeLoss(const SoundboardConfig& board, const BoardModes& modes, std::size_t m) noexcept {
    const double rim = m < modes.rimShares.size() ? modes.rimShares[m] : 0.0;
    return ((1.0 - rim) * board.lossFactor) + (rim * board.rimLoss);
}

double ribCutoff(const SoundboardConfig& board) {
    const PlainPlate plate = plainPlate(board, board.thickness * metresPerMillimetre);
    const double k = std::numbers::pi / (board.ribSpacing * metresPerMillimetre);
    return k * k * std::sqrt(plate.alongGrain / plate.mass) / (2.0 * std::numbers::pi);
}

std::optional<BoardModes> solveBoardModes(const SoundboardConfig& board,
                                          const StringConfig& strings,
                                          const std::stop_token& stop) {
    const SoundboardLayout layout = layOutSoundboard(board, strings);
    if (layout.outlineCrosses || layout.outline.size() < 3) {
        return std::nullopt;
    }
    BoardModes modes;
    modes.cutoff = ribCutoff(board);
    modes.upTo = std::min(modes.cutoff, highestSolved);

    // The mesh's size: a few elements to the shortest bending wave solved, across the grain of
    // the plain board.
    const double thickness = board.thickness * metresPerMillimetre;
    const PlainPlate plain = plainPlate(board, thickness);
    const double omega = 2.0 * std::numbers::pi * modes.upTo;
    const double wavelength =
        2.0 * std::numbers::pi * std::pow(plain.acrossGrain / (plain.mass * omega * omega), 0.25);
    const double size = std::clamp(wavelength / elementsPerWavelength, 0.008, 0.04);

    // The ribs' frame: u along them, v across them.
    const double ribAngle = board.ribAngle * std::numbers::pi / 180.0;
    const BoardPoint along{.x = std::cos(ribAngle), .y = std::sin(ribAngle)};
    const BoardPoint across{.x = -along.y, .y = along.x};
    const auto toBoard = [&](double u, double v) {
        return BoardPoint{.x = (u * along.x) + (v * across.x), .y = (u * along.y) + (v * across.y)};
    };
    double uMin = std::numeric_limits<double>::infinity();
    double uMax = -uMin;
    double vMin = uMin;
    double vMax = -uMin;
    for (const BoardPoint& p : layout.outline) {
        uMin = std::min(uMin, dot(p, along));
        uMax = std::max(uMax, dot(p, along));
        vMin = std::min(vMin, dot(p, across));
        vMax = std::max(vMax, dot(p, across));
    }
    std::vector<RibSpan> ribs;
    for (const Rib& rib : layout.ribs) {
        const double a = dot(rib.from, along);
        const double b = dot(rib.to, along);
        ribs.push_back(
            {.across = dot(rib.from, across), .from = std::min(a, b), .to = std::max(a, b)});
    }

    // Grid lines across the ribs (v) fall on every rib's edges, so each rib is a row of elements
    // exactly its width; between them, as many as keep each element under `size`. Along the ribs
    // (u), evenly.
    std::vector<double> breaks{vMin, vMax};
    const double halfRib = layout.ribWidth / 2.0;
    for (const RibSpan& rib : ribs) {
        for (const double edge : {rib.across - halfRib, rib.across + halfRib}) {
            if (edge > vMin && edge < vMax) {
                breaks.push_back(edge);
            }
        }
    }
    std::ranges::sort(breaks);
    const auto [last, end] =
        std::ranges::unique(breaks, [](double a, double b) { return std::abs(a - b) < 1e-6; });
    breaks.erase(last, end);
    std::vector<double> vLines;
    for (std::size_t i = 0; i + 1 < breaks.size(); ++i) {
        const double gap = breaks[i + 1] - breaks[i];
        const auto parts = static_cast<std::size_t>(std::max(1.0, std::ceil(gap / size)));
        for (std::size_t k = 0; k < parts; ++k) {
            vLines.push_back(breaks[i] +
                             (gap * static_cast<double>(k) / static_cast<double>(parts)));
        }
    }
    vLines.push_back(vMax);
    const auto uParts = static_cast<std::size_t>(std::max(1.0, std::ceil((uMax - uMin) / size)));
    std::vector<double> uLines;
    for (std::size_t k = 0; k <= uParts; ++k) {
        uLines.push_back(uMin +
                         ((uMax - uMin) * static_cast<double>(k) / static_cast<double>(uParts)));
    }

    // The elements whose centres lie on the board.
    const std::size_t nu = uLines.size();
    const std::size_t nv = vLines.size();
    std::vector<bool> kept((nu - 1) * (nv - 1), false);
    const auto cell = [nu](std::size_t i, std::size_t j) { return (j * (nu - 1)) + i; };
    bool any = false;
    for (std::size_t j = 0; j + 1 < nv; ++j) {
        for (std::size_t i = 0; i + 1 < nu; ++i) {
            const BoardPoint centre =
                toBoard((uLines[i] + uLines[i + 1]) / 2.0, (vLines[j] + vLines[j + 1]) / 2.0);
            kept[cell(i, j)] = inside(layout.outline, centre);
            any = any || kept[cell(i, j)];
        }
    }
    if (!any) {
        return std::nullopt;
    }

    // Number the nodes the kept elements use, along the grid's shorter side first, so the
    // stiffness's band is narrow. A node beside any element not kept is on the rim: clamped.
    const bool uFirst = nu <= nv;
    const std::size_t fast = uFirst ? nu : nv;
    const std::size_t slow = uFirst ? nv : nu;
    // Whether the element down and left of node (i, j) by (di, dj) elements is kept.
    const auto keptBefore = [&](std::size_t i, std::size_t j, std::size_t di, std::size_t dj) {
        if (i < di || j < dj || i - di >= nu - 1 || j - dj >= nv - 1) {
            return false;
        }
        return static_cast<bool>(kept[cell(i - di, j - dj)]);
    };
    constexpr auto none = static_cast<std::size_t>(-1);
    std::vector<std::size_t> nodeAt(nu * nv, none);
    fem::Plate plate;
    for (std::size_t b = 0; b < slow; ++b) {
        for (std::size_t a = 0; a < fast; ++a) {
            const std::size_t i = uFirst ? a : b;
            const std::size_t j = uFirst ? b : a;
            const int around = static_cast<int>(keptBefore(i, j, 1, 1)) +
                               static_cast<int>(keptBefore(i, j, 0, 1)) +
                               static_cast<int>(keptBefore(i, j, 1, 0)) +
                               static_cast<int>(keptBefore(i, j, 0, 0));
            if (around == 0) {
                continue;
            }
            nodeAt[(j * nu) + i] = plate.nodes.size();
            const BoardPoint p = toBoard(uLines[i], vLines[j]);
            plate.nodes.push_back({.x = p.x, .y = p.y});
            plate.holds.push_back(around == 4 ? fem::holdNone : fem::holdAll);
        }
    }
    for (std::size_t j = 0; j + 1 < nv; ++j) {
        for (std::size_t i = 0; i + 1 < nu; ++i) {
            if (kept[cell(i, j)]) {
                plate.elements.push_back({nodeAt[(j * nu) + i], nodeAt[(j * nu) + i + 1],
                                          nodeAt[((j + 1) * nu) + i + 1],
                                          nodeAt[((j + 1) * nu) + i]});
            }
        }
    }

    const std::vector<double> rimMass =
        board.rimThickness > 0.0 ? addRim(board, layout.outline, uLines, vLines, kept, nodeAt, plate)
                                 : std::vector<double>(plate.nodes.size(), 0.0);

    // The cross-section at each point: the rib under the board where there is one, scalloped toward
    // its ends; the board itself, thinning toward the rim; and the bridge on top where there is
    // one.
    double deepest = 0.0; // the farthest any element's centre lies from the rim
    for (const auto& element : plate.elements) {
        BoardPoint centre;
        for (const std::size_t n : element) {
            centre.x += plate.nodes[n].x / 4.0;
            centre.y += plate.nodes[n].y / 4.0;
        }
        deepest = std::max(deepest, distanceToEdge(layout.outline, centre));
    }
    std::vector<Bridge> bridges(2);
    bridges[0].height = board.bassBridgeHeight * metresPerMillimetre;
    bridges[1].height = board.bridgeHeight * metresPerMillimetre;
    for (const KeyStrings& key : layout.keys) {
        if (key.onBoard) {
            bridges[key.bassBridge ? 0 : 1].points.push_back(key.bridge);
        }
    }
    const fem::Wood spruce = spruceOf(board);
    const double halfBridge = board.bridgeWidth * metresPerMillimetre / 2.0;
    plate.section = [&](fem::Point point) {
        const BoardPoint p{.x = point.x, .y = point.y};
        const double depth = distanceToEdge(layout.outline, p);
        const double h = thicknessAt(board, depth, deepest);
        std::array<fem::Layer, 3> layers{};
        std::size_t count = 0;
        layers[count++] = {.wood = spruce,
                           .grainAngle = ribAngle + (std::numbers::pi / 2.0),
                           .bottom = 0.0,
                           .top = h};
        const double u = dot(p, along);
        const double v = dot(p, across);
        for (const RibSpan& rib : ribs) {
            if (std::abs(v - rib.across) <= halfRib && u >= rib.from && u <= rib.to) {
                const double height = ribHeightAt(board, std::min(u - rib.from, rib.to - u));
                if (height > 0.0) {
                    layers[count++] = {
                        .wood = spruce, .grainAngle = ribAngle, .bottom = -height, .top = 0.0};
                }
                break;
            }
        }
        if (const auto bridge = onBridge(bridges, halfBridge, p);
            bridge.has_value() && bridge->height > 0.0) {
            layers[count++] = {
                .wood = beech, .grainAngle = bridge->angle, .bottom = h, .top = h + bridge->height};
        }
        return fem::sectionOf(std::span<const fem::Layer>(layers).first(count));
    };

    auto solved = fem::plateModes(plate, modes.upTo, mostModes, stop);
    if (!solved) {
        return std::nullopt;
    }
    modes.frequencies = std::move(solved->frequencies);
    modes.shapes = std::move(solved->shapes);
    for (const auto& shape : modes.shapes) {
        double rim = 0.0;
        for (std::size_t n = 0; n < shape.size(); ++n) {
            rim += rimMass[n] * shape[n] * shape[n];
        }
        modes.rimShares.push_back(std::clamp(rim, 0.0, 1.0)); // mass-normalised: all of it is 1
    }
    for (const fem::Point& p : plate.nodes) {
        modes.nodes.push_back({.x = p.x, .y = p.y});
    }
    modes.elements = std::move(plate.elements);
    modes.deepest = deepest;
    modes.board = board;
    return modes;
}

} // namespace pianolab::models
