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

constexpr double metresPerMillimetre = 0.001;
constexpr double pascalsPerGigapascal = 1e9;

/// Spruce's shear through its thickness, which the settings leave alone: along the grain (G_LT)
/// and the weak rolling shear across it (G_RT). Chabassier and Duruflé, INRIA RT-0425.
constexpr double spruceShearAlongThickness = 0.72e9;
constexpr double spruceRollingShear = 0.039e9;

/// The bridges' beech (Chabassier and Duruflé, INRIA RT-0425).
constexpr fem::Wood beech{.density = 750.0,
                          .alongGrain = 13.7e9,
                          .acrossGrain = 2.24e9,
                          .shear = 1.61e9,
                          .poisson = 0.3,
                          .shearAlongThickness = 1.06e9,
                          .shearAcrossThickness = 0.46e9};

/// Elements per bending wavelength at the highest frequency solved, across the grain (the
/// shortest waves).
constexpr double elementsPerWavelength = 8.0;

/// The most modes solved, whatever the board.
constexpr std::size_t mostModes = 3000;

fem::Wood spruceOf(const SoundboardConfig& board) {
    return {.density = board.spruceDensity,
            .alongGrain = board.spruceAlongGrain * pascalsPerGigapascal,
            .acrossGrain = board.spruceAcrossGrain * pascalsPerGigapascal,
            .shear = board.spruceShear * pascalsPerGigapascal,
            .poisson = board.sprucePoisson,
            .shearAlongThickness = spruceShearAlongThickness,
            .shearAcrossThickness = spruceRollingShear};
}

/// The bending stiffness along (D1) and across (D2) the grain of a spruce plate `h` thick, and its
/// mass per area.
struct PlainPlate {
    double alongGrain = 0.0;
    double acrossGrain = 0.0;
    double mass = 0.0;
};

PlainPlate plainPlate(const SoundboardConfig& board, double h) {
    const fem::Wood wood = spruceOf(board);
    const double nu21 = wood.poisson * wood.acrossGrain / wood.alongGrain;
    const double d = h * h * h / (12.0 * (1.0 - (wood.poisson * nu21)));
    return {.alongGrain = wood.alongGrain * d,
            .acrossGrain = wood.acrossGrain * d,
            .mass = wood.density * h};
}

double dot(BoardPoint a, BoardPoint b) noexcept {
    return (a.x * b.x) + (a.y * b.y);
}

/// The distance from `p` to the segment a-b, and how far along it (0..1) the nearest point is.
struct Nearest {
    double distance = std::numeric_limits<double>::infinity();
    double along = 0.0;
};

Nearest nearestOnSegment(BoardPoint p, BoardPoint a, BoardPoint b) noexcept {
    const BoardPoint ab{.x = b.x - a.x, .y = b.y - a.y};
    const BoardPoint ap{.x = p.x - a.x, .y = p.y - a.y};
    const double length2 = dot(ab, ab);
    const double t = length2 > 0.0 ? std::clamp(dot(ap, ab) / length2, 0.0, 1.0) : 0.0;
    const double dx = ap.x - (t * ab.x);
    const double dy = ap.y - (t * ab.y);
    return {.distance = std::hypot(dx, dy), .along = t};
}

/// The distance from `p` to the closed polygon `outline`'s edge.
double distanceToEdge(const std::vector<BoardPoint>& outline, BoardPoint p) noexcept {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < outline.size(); ++i) {
        best = std::min(
            best, nearestOnSegment(p, outline[i], outline[(i + 1) % outline.size()]).distance);
    }
    return best;
}

/// True when `p` is inside the closed polygon `outline` (even-odd rule).
bool inside(const std::vector<BoardPoint>& outline, BoardPoint p) noexcept {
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

} // namespace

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

    // The cross-section at each point: the rib under the board where there is one, the board
    // itself, thinning toward the rim, and the bridge on top where there is one.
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
    const double edge = board.edgeThickness * metresPerMillimetre;
    const double ribHeight = board.ribHeight * metresPerMillimetre;
    const double halfBridge = board.bridgeWidth * metresPerMillimetre / 2.0;
    plate.section = [&](fem::Point point) {
        const BoardPoint p{.x = point.x, .y = point.y};
        const double depth = distanceToEdge(layout.outline, p);
        const double share = deepest > 0.0 ? std::min(1.0, 2.0 * depth / deepest) : 1.0;
        const double h = edge + ((thickness - edge) * share);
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
                if (ribHeight > 0.0) {
                    layers[count++] = {
                        .wood = spruce, .grainAngle = ribAngle, .bottom = -ribHeight, .top = 0.0};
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
    for (const fem::Point& p : plate.nodes) {
        modes.nodes.push_back({.x = p.x, .y = p.y});
    }
    modes.elements = std::move(plate.elements);
    return modes;
}

} // namespace pianolab::models
