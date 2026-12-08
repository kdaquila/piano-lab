#include "board_geometry.hpp"

#include <pianolab/models/directivity.hpp>
#include <pianolab/models/key_hearing.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <future>
#include <limits>
#include <numbers>
#include <thread>
#include <vector>

namespace pianolab::models {

namespace {

using Complex = std::complex<double>;

/// The directions looked at, in degrees: every 10 round, and up and down the middles of ten bands
/// 18 wide, which tile the sphere with none in the board's plane, where its two faces' ways part.
constexpr double azimuthStep = 10.0;
constexpr double elevationStep = 18.0;
constexpr std::array<double, 10> elevationsLooked{-81.0, -63.0, -45.0, -27.0, -9.0,
                                                  9.0,   27.0,  45.0,  63.0,  81.0};

/// One way from a patch to a far point: how long, and how much of it gets there (1 unshaded).
struct Way {
    double length = 0.0;
    double fresnel = std::numeric_limits<double>::quiet_NaN(); ///< see `lidReach`; NaN: whole
    double sign = 1.0;  ///< -1 for the face pushing the air the other way
    bool round = false; ///< round the rim, from the board's far face
};

/// What gets through of a way at `frequency`: its own Fresnel factor, or all of it.
double through(const Way& way, double frequency) noexcept {
    return std::isnan(way.fresnel) ? 1.0 : lidReach(way.fresnel, frequency);
}

/// The ways from `patch` to `to`: straight from the face toward it, round the rim from the other,
/// and off the lid when `to` is above the board.
std::vector<Way> waysTo(const detail::Patch& patch, const ListeningPoint& to,
                        const std::vector<BoardPoint>& edge, double depth, const Lid& lid) {
    std::vector<Way> ways;
    const double dx = to.x - patch.middle.x;
    const double dy = to.y - patch.middle.y;
    const double straight = std::sqrt((dx * dx) + (dy * dy) + (to.z * to.z));
    const bool above = to.z > 0.0;
    // Straight from the face toward it: the top face above, shaded where its way crosses the lid
    // (what gets past is the shadow's edge, `lidReach(-fresnel)`); the underside below.
    const double shade =
        above ? lidShade(lid, patch.middle, to) : std::numeric_limits<double>::quiet_NaN();
    ways.push_back({.length = straight, .fresnel = -shade, .sign = above ? 1.0 : -1.0});
    // The other face, round the rim: the shortest way along the board to its edge, round the rim,
    // and straight on.
    double shortest = std::numeric_limits<double>::infinity();
    for (const BoardPoint& point : edge) {
        const double along = std::hypot(point.x - patch.middle.x, point.y - patch.middle.y);
        const double ex = to.x - point.x;
        const double ey = to.y - point.y;
        shortest = std::min(shortest, along + (2.0 * depth) +
                                          std::sqrt((ex * ex) + (ey * ey) + (to.z * to.z)));
    }
    if (std::isfinite(shortest)) {
        ways.push_back({.length = shortest, .sign = above ? -1.0 : 1.0, .round = true});
    }
    // The top face again, off the lid.
    const LidReflection off = reflectionOf(lid, patch.middle, to);
    if (off.length > 0.0) {
        ways.push_back({.length = off.length, .fresnel = off.fresnel, .sign = 1.0});
    }
    return ways;
}

} // namespace

Directivity directivityOf(const BoardModes& modes, const Lid& lid, double rimDepth) {
    using std::numbers::pi;
    Directivity result;
    const auto azimuthCount = static_cast<std::size_t>(360.0 / azimuthStep);
    for (std::size_t a = 0; a < azimuthCount; ++a) {
        result.azimuths.push_back(static_cast<double>(a) * azimuthStep);
    }
    result.elevations.assign(elevationsLooked.begin(), elevationsLooked.end());
    const std::vector<detail::Patch> patches = detail::patchesOf(modes);
    const std::vector<BoardPoint> edge = detail::edgeOf(modes);
    const double depth = rimDepth * detail::metresPerMillimetre;
    // The board's middle, by area: where the directions are looked from.
    BoardPoint middle{};
    double area = 0.0;
    for (const auto& patch : patches) {
        middle.x += patch.middle.x * patch.area;
        middle.y += patch.middle.y * patch.area;
        area += patch.area;
    }
    if (area > 0.0) {
        middle.x /= area;
        middle.y /= area;
    }

    const std::size_t directions = result.azimuths.size() * result.elevations.size();
    const std::size_t bands = directivityBands.size();
    // Each band's pressure squared at each direction.
    std::vector<std::vector<double>> squared(bands, std::vector<double>(directions, 0.0));
    const auto bandOf = [](double frequency) -> std::size_t {
        for (std::size_t b = 0; b < directivityBands.size(); ++b) {
            if (frequency < directivityBands.at(b) * std::numbers::sqrt2) {
                return frequency >= directivityBands.at(b) / std::numbers::sqrt2
                           ? b
                           : directivityBands.size();
            }
        }
        return directivityBands.size();
    };
    // The modes in the bands, each alone at 1 m/s: their bands, and each patch's mean deflection
    // times its area.
    const std::size_t count = std::min(modes.frequencies.size(), modes.shapes.size());
    std::vector<std::size_t> inBand;
    std::vector<std::vector<double>> weights;
    for (std::size_t m = 0; m < count; ++m) {
        if (bandOf(modes.frequencies.at(m)) >= bands) {
            continue;
        }
        inBand.push_back(m);
        std::vector<double> weight(patches.size());
        for (std::size_t p = 0; p < patches.size(); ++p) {
            weight[p] = detail::meanShape(modes, m, p) * patches[p].area;
        }
        weights.push_back(std::move(weight));
    }
    // One direction: the pressure squared each band gets there, at 1 m/s.
    using Bands = std::array<double, directivityBands.size()>;
    const auto look = [&](std::size_t d) {
        Bands heard{};
        const std::size_t e = d / result.azimuths.size();
        const std::size_t a = d % result.azimuths.size();
        const double up = result.elevations.at(e) * pi / 180.0;
        const double round = result.azimuths.at(a) * pi / 180.0;
        const ListeningPoint to{
            .x = middle.x + (directivityDistance * std::cos(up) * std::cos(round)),
            .y = middle.y + (directivityDistance * std::cos(up) * std::sin(round)),
            .z = directivityDistance * std::sin(up)};
        std::vector<std::vector<Way>> ways;
        ways.reserve(patches.size());
        for (const auto& patch : patches) {
            ways.push_back(waysTo(patch, to, edge, depth, lid));
        }
        // The modes: the Rayleigh integral, i omega rho / (2 pi) times the sum of e^(-ikr) / r dA
        // over each face's ways.
        for (std::size_t i = 0; i < inBand.size(); ++i) {
            const double frequency = modes.frequencies.at(inBand[i]);
            const double k = 2.0 * pi * frequency / soundSpeed;
            Complex sum{};
            for (std::size_t p = 0; p < patches.size(); ++p) {
                for (const Way& way : ways[p]) {
                    sum +=
                        std::polar(way.sign * weights[i][p] * through(way, frequency) / way.length,
                                   -k * way.length);
                }
            }
            const double omega = 2.0 * pi * frequency;
            heard.at(bandOf(frequency)) += std::norm(omega * airDensity / (2.0 * pi) * sum);
        }
        // Above the modes, the board statistical: each patch alone at 1 m/s, its ways' powers
        // added, the top face above the board, the underside below.
        for (std::size_t b = 0; b < bands; ++b) {
            const double frequency = directivityBands.at(b);
            if (frequency <= modes.upTo) {
                continue;
            }
            const double omega = 2.0 * pi * frequency;
            for (std::size_t p = 0; p < patches.size(); ++p) {
                for (const Way& way : ways[p]) {
                    if (way.round) {
                        continue; // the board shades its far face here (step 6.5)
                    }
                    const double pressure = omega * airDensity / (2.0 * pi) * patches[p].area *
                                            through(way, frequency) / way.length;
                    heard.at(b) += pressure * pressure;
                }
            }
        }
        return heard;
    };
    // The directions shared among the machine's threads: each reads what's above, which none
    // changes, and hands back its own directions' bands.
    const std::size_t threads =
        std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, directions);
    std::vector<std::future<std::vector<Bands>>> workers;
    workers.reserve(threads);
    for (std::size_t t = 0; t < threads; ++t) {
        workers.push_back(std::async(std::launch::async, [&look, t, threads, directions] {
            std::vector<Bands> mine;
            for (std::size_t d = t; d < directions; d += threads) {
                mine.push_back(look(d));
            }
            return mine;
        }));
    }
    for (std::size_t t = 0; t < threads; ++t) {
        const std::vector<Bands> mine = workers[t].get();
        for (std::size_t i = 0; i < mine.size(); ++i) {
            for (std::size_t b = 0; b < bands; ++b) {
                squared[b][t + (i * threads)] = mine[i].at(b);
            }
        }
    }
    // The power through each direction's share of the sphere, and each direction against the
    // average: each direction's cell, azimuthStep round by elevationStep up, its solid angle
    // exactly.
    const double degrees = pi / 180.0;
    for (std::size_t b = 0; b < bands; ++b) {
        double power = 0.0;
        double weight = 0.0;
        for (std::size_t e = 0; e < result.elevations.size(); ++e) {
            const double at = result.elevations.at(e);
            const double share = azimuthStep * degrees *
                                 (std::sin((at + (elevationStep / 2.0)) * degrees) -
                                  std::sin((at - (elevationStep / 2.0)) * degrees));
            for (std::size_t a = 0; a < result.azimuths.size(); ++a) {
                power += squared[b][(e * result.azimuths.size()) + a] * share;
                weight += share;
            }
        }
        const double mean = weight > 0.0 ? power / weight : 0.0;
        std::vector<double> index;
        index.reserve(directions);
        for (const double value : squared[b]) {
            index.push_back(mean > 0.0 && value > 0.0 ? 10.0 * std::log10(value / mean)
                                                      : -std::numeric_limits<double>::infinity());
        }
        result.index.push_back(std::move(index));
        result.power.push_back(power * directivityDistance * directivityDistance /
                               (airDensity * soundSpeed));
    }
    return result;
}

} // namespace pianolab::models
