#include "board_geometry.hpp"

#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/soundboard_modes.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <vector>

namespace pianolab::models {

namespace {

using detail::distanceToEdge;
using detail::dot;
using detail::plainPlate;
using detail::PlainPlate;
using detail::thicknessAt;

/// The ribs' frame: u along them, v across them (as the mesh's, soundboard_modes.cpp).
struct Frame {
    BoardPoint along;
    BoardPoint across;
};

Frame frameOf(const SoundboardConfig& board) {
    const double angle = board.ribAngle * std::numbers::pi / 180.0;
    const BoardPoint along{.x = std::cos(angle), .y = std::sin(angle)};
    return {.along = along, .across = {.x = -along.y, .y = along.x}};
}

/// Each mode's shape at `p`, by the bilinear shape of the element it's in (the mesh's elements are
/// rectangles in the ribs' frame); nothing when it's off the mesh.
std::optional<std::vector<double>> shapesAt(const BoardModes& modes, const Frame& frame,
                                            BoardPoint p) {
    const double u = dot(p, frame.along);
    const double v = dot(p, frame.across);
    for (const auto& element : modes.elements) {
        const BoardPoint a = modes.nodes[element[0]];
        const BoardPoint c = modes.nodes[element[2]];
        const double u0 = dot(a, frame.along);
        const double u1 = dot(c, frame.along);
        const double v0 = dot(a, frame.across);
        const double v1 = dot(c, frame.across);
        const double s = (u - u0) / (u1 - u0);
        const double t = (v - v0) / (v1 - v0);
        if (s < 0.0 || s > 1.0 || t < 0.0 || t > 1.0) {
            continue;
        }
        const std::array<double, 4> share = {(1.0 - s) * (1.0 - t), s * (1.0 - t), s * t,
                                             (1.0 - s) * t};
        std::vector<double> shapes(modes.shapes.size(), 0.0);
        for (std::size_t m = 0; m < modes.shapes.size(); ++m) {
            for (std::size_t k = 0; k < 4; ++k) {
                shapes[m] += share[k] * modes.shapes[m][element[k]];
            }
        }
        return shapes;
    }
    return std::nullopt;
}

/// How long the line across the ribs at `v` runs inside `outline`, along them.
double chord(const std::vector<BoardPoint>& outline, const Frame& frame, double v) {
    std::vector<double> crossings;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[(i + 1) % outline.size()];
        const double va = dot(a, frame.across) - v;
        const double vb = dot(b, frame.across) - v;
        if ((va < 0.0) != (vb < 0.0)) {
            const double ua = dot(a, frame.along);
            const double ub = dot(b, frame.along);
            crossings.push_back(ua + ((ub - ua) * va / (va - vb)));
        }
    }
    std::ranges::sort(crossings);
    double length = 0.0;
    for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
        length += crossings[i + 1] - crossings[i];
    }
    return length;
}

/// Where the strips between the ribs start and end, across the ribs: the rim on each side, and
/// every rib's centre line between.
std::vector<double> stripEdges(const SoundboardLayout& layout, const Frame& frame) {
    std::vector<double> edges;
    double low = 0.0;
    double high = 0.0;
    for (std::size_t i = 0; i < layout.outline.size(); ++i) {
        const double v = dot(layout.outline[i], frame.across);
        low = i == 0 ? v : std::min(low, v);
        high = i == 0 ? v : std::max(high, v);
    }
    edges.push_back(low);
    for (const Rib& rib : layout.ribs) {
        edges.push_back(dot(rib.from, frame.across));
    }
    edges.push_back(high);
    std::ranges::sort(edges);
    // A rib in two parts (across a concave side) is one edge.
    const auto [first, last] =
        std::ranges::unique(edges, [](double a, double b) { return std::abs(a - b) < 1e-6; });
    edges.erase(first, last);
    return edges;
}

} // namespace

KeyBridges keyBridges(const SoundboardConfig& current, const StringConfig& strings,
                      const BoardModes* modes) {
    using std::numbers::pi;
    // The board the modes were solved for, if solved: its own design, not the settings' newer one.
    const SoundboardConfig& board = modes != nullptr ? modes->board : current;
    const SoundboardLayout layout = layOutSoundboard(board, strings);
    const Frame frame = frameOf(board);
    const std::vector<double> edges = stripEdges(layout, frame);
    const double cutoff = ribCutoff(board);
    KeyBridges bridges;
    for (std::size_t key = 0; key < bridges.size(); ++key) {
        KeyBridge& bridge = bridges[key];
        const BoardPoint p = layout.keys[key].bridge;
        bridge.lossFactor = current.lossFactor;
        bridge.cutoff = cutoff;

        // The spruce at the bridge point.
        const double h = modes != nullptr
                             ? thicknessAt(board, distanceToEdge(layout.outline, p), modes->deepest)
                             : board.thickness * detail::metresPerMillimetre;
        const PlainPlate plate = plainPlate(board, h);
        bridge.rigidity = std::sqrt(plate.alongGrain / plate.mass);
        bridge.surfaceMass = plate.mass;
        bridge.zeta = std::sqrt(plate.alongGrain / plate.acrossGrain);
        bridge.gamma =
            std::clamp(plate.joined / std::sqrt(plate.alongGrain * plate.acrossGrain), -1.0, 1.0);
        // The orthotropic plate's mean: its modes per hertz, A / (2 (D1 D2 / (rho h)^2)^(1/4))
        // times F(alpha) / F(0), over four times its mass rho h A (eqs. 9 and 10).
        const double alpha = std::sqrt((1.0 - bridge.gamma) / 2.0);
        const double shape = std::comp_ellint_1(alpha) / (pi / 2.0);
        bridge.plate = shape / (8.0 * std::sqrt(plate.mass) *
                                std::pow(plate.alongGrain * plate.acrossGrain, 0.25));

        // The bridge there, of beech, its grain along it.
        const KeyStrings& lying = layout.keys[key];
        if (lying.onBoard) {
            const double height = (lying.bassBridge ? board.bassBridgeHeight : board.bridgeHeight) *
                                  detail::metresPerMillimetre;
            const double width = board.bridgeWidth * detail::metresPerMillimetre;
            bridge.bridgeMass = detail::beech.density * width * height;
            bridge.bridgeStiffness =
                detail::beech.alongGrain * width * height * height * height / 12.0;
        }

        // The strip it's on, and one each side.
        const double v = dot(p, frame.across);
        const auto upper = std::ranges::upper_bound(edges, v);
        if (upper != edges.begin() && upper != edges.end()) {
            const auto strip = static_cast<std::size_t>(upper - edges.begin()) - 1;
            for (std::size_t s = strip == 0 ? 0 : strip - 1; s <= strip + 1 && s + 1 < edges.size();
                 ++s) {
                const double width = edges[s + 1] - edges[s];
                const double length = chord(layout.outline, frame, (edges[s] + edges[s + 1]) / 2.0);
                if (width > 0.0 && length > 0.0) {
                    bridge.guides.push_back(
                        {.width = width, .length = length, .mass = plate.mass * width * length});
                }
            }
        }

        // The modes there.
        // A bridge point off the mesh (strings no board could carry) has none solved: there the
        // board is its plain plate at every frequency, as above what's solved.
        if (modes != nullptr) {
            if (const auto shapes = shapesAt(*modes, frame, p)) {
                bridge.upTo = modes->upTo;
                for (std::size_t m = 0; m < shapes->size(); ++m) {
                    bridge.modes.push_back({.frequency = modes->frequencies[m],
                                            .weight = (*shapes)[m] * (*shapes)[m],
                                            .shape = (*shapes)[m]});
                }
            }
        }
    }
    return bridges;
}

} // namespace pianolab::models
