#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

namespace pianolab::models {

namespace {

constexpr double metresPerMillimetre = 0.001;

/// Radians in `degrees`.
double radians(double degrees) noexcept {
    return degrees * std::numbers::pi / 180.0;
}

BoardPoint operator+(BoardPoint a, BoardPoint b) noexcept {
    return {.x = a.x + b.x, .y = a.y + b.y};
}

BoardPoint operator-(BoardPoint a, BoardPoint b) noexcept {
    return {.x = a.x - b.x, .y = a.y - b.y};
}

BoardPoint operator*(double s, BoardPoint a) noexcept {
    return {.x = s * a.x, .y = s * a.y};
}

/// The cross product's z: positive when `b` turns counterclockwise from `a`.
double cross(BoardPoint a, BoardPoint b) noexcept {
    return (a.x * b.y) - (a.y * b.x);
}

/// How many straight pieces draw the bent side: fine enough that the drawing and the board
/// (6.2's later steps mesh it) follow the curve to well under a millimetre on a grand.
constexpr std::size_t bentSidePieces = 48;

/// The outline (see `SoundboardConfig`), in metres.
std::vector<BoardPoint> outlineOf(const SoundboardConfig& board) {
    const double w = board.width * metresPerMillimetre;
    const double l = board.length * metresPerMillimetre;
    // A cheek longer than the spine, or a tail wider than the front, would fold the outline over
    // itself; the board is as long and as wide as its spine and front edge.
    const double cheek = std::min(board.cheekLength * metresPerMillimetre, l);
    const double tail = std::min(board.tailWidth * metresPerMillimetre, w);

    std::vector<BoardPoint> outline{{.x = 0.0, .y = 0.0}, {.x = w, .y = 0.0}};
    const BoardPoint p0{.x = w, .y = cheek};
    const BoardPoint p1{.x = board.bendX * metresPerMillimetre,
                        .y = board.bendY * metresPerMillimetre};
    const BoardPoint p3{.x = tail, .y = l};
    const BoardPoint p2{.x = tail + (board.tailCurve * metresPerMillimetre), .y = l};
    constexpr double same = 1e-9;
    if (std::abs(p0.x - p3.x) < same && std::abs(p0.y - p3.y) < same) {
        outline.push_back(p0); // no bent side: an upright's rectangle
    } else {
        for (std::size_t i = 0; i <= bentSidePieces; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(bentSidePieces);
            const double u = 1.0 - t;
            outline.push_back((u * u * u) * p0 + (3.0 * u * u * t) * p1 + (3.0 * u * t * t) * p2 +
                              (t * t * t) * p3);
        }
    }
    outline.push_back({.x = 0.0, .y = l});
    // Drop points that repeat the one before (a cheek or a tail of no length).
    std::vector<BoardPoint> distinct;
    for (const BoardPoint& p : outline) {
        if (distinct.empty() || std::abs(p.x - distinct.back().x) > same ||
            std::abs(p.y - distinct.back().y) > same) {
            distinct.push_back(p);
        }
    }
    if (distinct.size() > 1 && std::abs(distinct.front().x - distinct.back().x) < same &&
        std::abs(distinct.front().y - distinct.back().y) < same) {
        distinct.pop_back();
    }
    return distinct;
}

/// True when segments a-b and c-d cross, other than at an end they share.
bool segmentsCross(BoardPoint a, BoardPoint b, BoardPoint c, BoardPoint d) noexcept {
    const double d1 = cross(b - a, c - a);
    const double d2 = cross(b - a, d - a);
    const double d3 = cross(d - c, a - c);
    const double d4 = cross(d - c, b - c);
    return ((d1 > 0.0 && d2 < 0.0) || (d1 < 0.0 && d2 > 0.0)) &&
           ((d3 > 0.0 && d4 < 0.0) || (d3 < 0.0 && d4 > 0.0));
}

/// True when the closed polygon `outline` crosses itself.
bool crossesItself(const std::vector<BoardPoint>& outline) noexcept {
    const std::size_t n = outline.size();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1) {
                continue; // neighbours, through the closing edge
            }
            if (segmentsCross(outline[i], outline[(i + 1) % n], outline[j], outline[(j + 1) % n])) {
                return true;
            }
        }
    }
    return false;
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

/// The centroid of the closed polygon `outline` (its centre of area).
BoardPoint centroid(const std::vector<BoardPoint>& outline) noexcept {
    double area = 0.0;
    BoardPoint sum;
    const std::size_t n = outline.size();
    for (std::size_t i = 0; i < n; ++i) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[(i + 1) % n];
        const double c = cross(a, b);
        area += c;
        sum = sum + (c * (a + b));
    }
    if (std::abs(area) < 1e-12) {
        return outline.empty() ? BoardPoint{} : outline.front();
    }
    return (1.0 / (3.0 * area)) * sum;
}

/// The ribs: `board.ribs` parallel lines `ribSpacing` apart, centred on the board's centre of
/// area, each kept where it lies on the board.
std::vector<Rib> ribsOf(const SoundboardConfig& board, const std::vector<BoardPoint>& outline) {
    std::vector<Rib> ribs;
    if (board.ribs == 0 || outline.size() < 3) {
        return ribs;
    }
    const double angle = radians(board.ribAngle);
    const BoardPoint along{.x = std::cos(angle), .y = std::sin(angle)};
    const BoardPoint across{.x = -along.y, .y = along.x};
    const BoardPoint centre = centroid(outline);
    const double spacing = board.ribSpacing * metresPerMillimetre;
    const std::size_t n = outline.size();
    for (std::size_t r = 0; r < board.ribs; ++r) {
        const double offset =
            (static_cast<double>(r) - (static_cast<double>(board.ribs - 1) / 2.0)) * spacing;
        const BoardPoint origin = centre + (offset * across);
        // Which side of the rib's line each corner lies on (0 on it), and how far along it.
        constexpr double onLine = 1e-12;
        std::vector<int> side(n);
        std::vector<double> distance(n);
        for (std::size_t i = 0; i < n; ++i) {
            const double d = cross(along, outline[i] - origin);
            side[i] = d > onLine ? 1 : (d < -onLine ? -1 : 0);
            distance[i] =
                ((outline[i].x - origin.x) * along.x) + ((outline[i].y - origin.y) * along.y);
        }
        // Where the rib's line crosses the outline, as distances along it from `origin`: through
        // an edge whose ends lie on opposite sides, or through a corner on the line whose
        // neighbours (the nearest off it) lie on opposite sides. A corner it only touches, or an
        // edge it runs along, isn't a crossing.
        std::vector<double> hits;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t j = (i + 1) % n;
            if (side[i] * side[j] < 0) {
                const double di = cross(along, outline[i] - origin);
                const double dj = cross(along, outline[j] - origin);
                hits.push_back(distance[i] + ((distance[j] - distance[i]) * di / (di - dj)));
            } else if (side[i] == 0) {
                std::size_t before = (i + n - 1) % n;
                while (side[before] == 0 && before != i) {
                    before = (before + n - 1) % n;
                }
                std::size_t after = j;
                while (side[after] == 0 && after != i) {
                    after = (after + 1) % n;
                }
                // Only the first corner of a run along the line counts, so each crossing is one.
                const bool firstOfRun = side[(i + n - 1) % n] != 0;
                if (firstOfRun && side[before] * side[after] < 0) {
                    hits.push_back(distance[i]);
                }
            }
        }
        std::ranges::sort(hits);
        for (std::size_t h = 0; h + 1 < hits.size(); h += 2) {
            ribs.push_back(
                {.from = origin + (hits[h] * along), .to = origin + (hits[h + 1] * along)});
        }
    }
    return ribs;
}

} // namespace

engine_core::Validated<SoundboardConfig> validate(const SoundboardConfig& config,
                                                  std::string_view prefix) {
    std::vector<engine_core::Error> errors;
    SoundboardConfig checked =
        engine_core::checkFields(config, prefix, soundboardConfigFields, errors);
    return {.config = engine_core::detail::makeValid(checked), .errors = std::move(errors)};
}

SoundboardLayout layOutSoundboard(const SoundboardConfig& board, const StringConfig& strings) {
    SoundboardLayout layout;
    layout.outline = outlineOf(board);
    layout.outlineCrosses = crossesItself(layout.outline);
    layout.ribs = ribsOf(board, layout.outline);
    layout.ribWidth = board.ribWidth * metresPerMillimetre;

    const double rise = std::tan(radians(board.stringStartAngle));
    const double start = board.stringStart * metresPerMillimetre;
    const std::size_t bass = std::min(board.bassBridgeKeys, engine_core::keyCount - 1);
    for (std::size_t k = 0; k < engine_core::keyCount; ++k) {
        const bool onBass = k < bass;
        // Where this key sits in its section, 0 at its first key and 1 at its last.
        const std::size_t first = onBass ? 0 : bass;
        const std::size_t last = onBass ? bass - 1 : engine_core::keyCount - 1;
        const double t =
            last > first ? static_cast<double>(k - first) / static_cast<double>(last - first) : 0.0;
        const double x0 = onBass ? board.bassFirst : board.trebleFirst;
        const double x1 = onBass ? board.bassLast : board.trebleLast;
        const double a0 = onBass ? board.bassAngleFirst : board.trebleAngleFirst;
        const double a1 = onBass ? board.bassAngleLast : board.trebleAngleLast;
        const double x = (x0 + (t * (x1 - x0))) * metresPerMillimetre;
        const double angle = radians(a0 + (t * (a1 - a0)));
        const int note = engine_core::lowestNote + static_cast<int>(k);
        const double length = engine_core::curveAt(strings.length, note) * metresPerMillimetre;
        const BoardPoint from{.x = x, .y = start + (x * rise)};
        const BoardPoint to =
            from + BoardPoint{.x = length * std::sin(angle), .y = length * std::cos(angle)};
        layout.keys.at(k) = {.start = from,
                             .bridge = to,
                             .bassBridge = onBass,
                             .onBoard = inside(layout.outline, to)};
    }
    return layout;
}

} // namespace pianolab::models
