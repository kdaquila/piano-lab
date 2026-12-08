#include "board_geometry.hpp"

#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/hearing.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

namespace pianolab::models {

namespace {

/// Middle C, whose strings the head is centred on.
constexpr int middleC = 60;

/// A seated player's ears, from the strings' front ends at middle C, in metres (see the top of
/// hearing.hpp): for a grand, back toward the player and up from the board; for an upright, down
/// from the board's top edge and out in front of it.
constexpr double grandBack = 0.75;
constexpr double grandUp = 0.55;
constexpr double uprightDown = 0.1;
constexpr double uprightOut = 0.7;

/// Brown and Duda's head shadow: how far round the head the shadow is deepest (150 degrees from
/// the ear), and how far it cuts there (alpha 0.1, 20 dB).
constexpr double deepestShadow = 150.0 / 180.0 * std::numbers::pi;
constexpr double leastAlpha = 0.1;

/// The Fresnel integrals C(x) and S(x), from Abramowitz and Stegun's auxiliary functions (7.3.9,
/// 7.3.10, with 7.3.32 and 7.3.33, within 2e-3 for x >= 0); both odd.
std::array<double, 2> fresnelIntegrals(double x) noexcept {
    const double z = std::abs(x);
    const double f = (1.0 + (0.926 * z)) / (2.0 + (1.792 * z) + (3.104 * z * z));
    const double g = 1.0 / (2.0 + (4.142 * z) + (3.492 * z * z) + (6.670 * z * z * z));
    const double phase = std::numbers::pi * z * z / 2.0;
    const double c = 0.5 + (f * std::sin(phase)) - (g * std::cos(phase));
    const double sine = 0.5 - (f * std::cos(phase)) - (g * std::sin(phase));
    return x < 0.0 ? std::array{-c, -sine} : std::array{c, sine};
}

} // namespace

Lid lidFor(const SoundboardConfig& board, const SoundboardLayout& layout) {
    Lid lid;
    if (board.upright != 0 || board.lid == 0 || board.lid >= lidAngles.size()) {
        return lid;
    }
    lid.open = true;
    lid.height = lidHeight;
    lid.angle = lidAngles.at(board.lid) * std::numbers::pi / 180.0;
    lid.outline = layout.outline;
    return lid;
}

LidReflection reflectionOf(const Lid& lid, BoardPoint point, const ListeningPoint& ear) {
    if (!lid.open || lid.outline.size() < 3) {
        return {};
    }
    // The lid's plane passes through the hinge (x = 0, z = height) and rises along (cos, 0, sin);
    // its normal, (-sin, 0, cos), points up away from the board.
    const double along = std::cos(lid.angle);
    const double up = std::sin(lid.angle);
    const auto side = [&](double x, double z) { return (-up * x) + (along * (z - lid.height)); };
    const double fromPoint = side(point.x, 0.0);
    const double fromEar = side(ear.x, ear.z);
    if (fromPoint >= 0.0 || fromEar >= 0.0) {
        return {}; // above the lid's plane it hears only the lid's back
    }
    // The point's mirror image in the lid's plane, and where the way from it to the ear meets it.
    const double imageX = point.x + (2.0 * fromPoint * up);
    const double imageZ = -(2.0 * fromPoint * along);
    const double t = -fromPoint / (-fromPoint - fromEar);
    const ListeningPoint at{.x = imageX + (t * (ear.x - imageX)),
                            .y = point.y + (t * (ear.y - point.y)),
                            .z = imageZ + (t * (ear.z - imageZ))};
    const double dx = ear.x - imageX;
    const double dy = ear.y - point.y;
    const double dz = ear.z - imageZ;
    const double length = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
    const double toLid = t * length;
    const double onward = length - toLid;
    // Off the lid and down past the board's plane: the case is in the way where the way crosses
    // that plane inside its outline.
    if (ear.z < 0.0 && at.z > 0.0) {
        const double s = at.z / (at.z - ear.z);
        if (detail::inside(lid.outline,
                           {.x = at.x + (s * (ear.x - at.x)), .y = at.y + (s * (ear.y - at.y))})) {
            return {};
        }
    }
    // Where it meets the lid, as the lid lies when closed: how far along it from the hinge.
    const double u = (along * at.x) + (up * (at.z - lid.height));
    const BoardPoint met{.x = u, .y = at.y};
    const double edge = detail::distanceToEdge(lid.outline, met);
    const double inside = detail::inside(lid.outline, met) ? edge : -edge;
    // The Fresnel parameter, nu = e sqrt(2 (d1 + d2) / (lambda d1 d2)), per square root of hertz.
    const double fresnel =
        inside * std::sqrt(2.0 * (toLid + onward) / (soundSpeed * std::max(toLid * onward, 1e-9)));
    return {.length = length, .fresnel = fresnel, .at = at};
}

double lidReach(double fresnel, double frequency) noexcept {
    // The half-plane's field past its edge: ((1 + i) / 2) times the integral of exp(-i pi t^2 / 2)
    // from -nu to infinity, whose size is sqrt((1/2 + C)^2 + (1/2 + S)^2) / sqrt(2).
    const auto [c, sine] = fresnelIntegrals(fresnel * std::sqrt(std::max(frequency, 0.0)));
    return std::sqrt(((0.5 + c) * (0.5 + c)) + ((0.5 + sine) * (0.5 + sine))) / std::numbers::sqrt2;
}

double lidShade(const Lid& lid, BoardPoint point, const ListeningPoint& to) {
    if (!lid.open || lid.outline.size() < 3) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double along = std::cos(lid.angle);
    const double up = std::sin(lid.angle);
    const auto side = [&](double x, double z) { return (-up * x) + (along * (z - lid.height)); };
    const double fromPoint = side(point.x, 0.0);
    const double fromTo = side(to.x, to.z);
    if (fromPoint >= 0.0 || fromTo <= 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double t = -fromPoint / (fromTo - fromPoint);
    const double dx = to.x - point.x;
    const double dy = to.y - point.y;
    const double dz = to.z;
    const double length = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
    const BoardPoint met{.x = (along * (point.x + (t * dx))) + (up * ((t * dz) - lid.height)),
                         .y = point.y + (t * dy)};
    const double edge = detail::distanceToEdge(lid.outline, met);
    const double inside = detail::inside(lid.outline, met) ? edge : -edge;
    const double toLid = t * length;
    const double onward = length - toLid;
    return inside * std::sqrt(2.0 * length / (soundSpeed * std::max(toLid * onward, 1e-9)));
}

double facingOf(const Listener& listener, std::size_t ear, const ListeningPoint& from) {
    const double hx = from.x - listener.head.x;
    const double hy = from.y - listener.head.y;
    const double hz = from.z - listener.head.z;
    const double away = std::sqrt((hx * hx) + (hy * hy) + (hz * hz));
    const double axis = ear == 0 ? -1.0 : 1.0;
    return away > 0.0 ? axis * hx / away : 0.0;
}

Listener listenerFor(const SoundboardConfig& board, const SoundboardLayout& layout) {
    const auto index = static_cast<std::size_t>(middleC - engine_core::lowestNote);
    const BoardPoint start = layout.keys.at(index).start;
    Listener listener;
    listener.head = board.upright
                        ? ListeningPoint{.x = start.x, .y = uprightDown, .z = uprightOut}
                        : ListeningPoint{.x = start.x, .y = start.y - grandBack, .z = grandUp};
    listener.ears = {
        ListeningPoint{
            .x = listener.head.x - listener.radius, .y = listener.head.y, .z = listener.head.z},
        ListeningPoint{
            .x = listener.head.x + listener.radius, .y = listener.head.y, .z = listener.head.z}};
    return listener;
}

std::complex<double> headShadow(double frequency, double facing, double radius) noexcept {
    const double angle = std::acos(std::clamp(facing, -1.0, 1.0));
    const double alpha =
        (1.0 + (leastAlpha / 2.0)) +
        ((1.0 - (leastAlpha / 2.0)) * std::cos(angle / deepestShadow * std::numbers::pi));
    // omega / (2 omega0), omega0 = c / a.
    const double x = 2.0 * std::numbers::pi * frequency * radius / (2.0 * soundSpeed);
    return std::complex<double>{1.0, alpha * x} / std::complex<double>{1.0, x};
}

std::array<double, 2> heardDirectly(const KeyHearing& hearing, const KeyBridge& bridge,
                                    double frequency) noexcept {
    using std::numbers::pi;
    double power = 0.0; // W, for a force of 1 N amplitude
    if (hearing.surfaceMass > 0.0) {
        power += airDensity / (4.0 * pi * soundSpeed * hearing.surfaceMass * hearing.surfaceMass);
    }
    if (hearing.rigidity > 0.0 && hearing.boardMass > 0.0 && bridge.lossFactor > 0.0) {
        const double coincidence = soundSpeed * soundSpeed / (2.0 * pi * hearing.rigidity);
        if (frequency > coincidence) {
            const double omega = 2.0 * pi * frequency;
            const double taken = 0.5 * std::max(0.0, mobility(bridge, frequency).real());
            // The board's mean square velocity amplitude: what it holds, taken / (eta omega), is
            // half its mass times that.
            const double squared = 2.0 * taken / (bridge.lossFactor * omega * hearing.boardMass);
            // sigma grows without bound at coincidence for an endless plate; a board's own size
            // bounds it, as an aperture of its width radiates at most about sqrt(k L).
            const double k = omega / soundSpeed;
            const double most = std::sqrt(k * std::sqrt(hearing.boardArea));
            const double sigma = std::min(1.0 / std::sqrt(1.0 - (coincidence / frequency)), most);
            power += 0.5 * airDensity * soundSpeed * hearing.boardArea * sigma * squared;
        }
    }
    std::array<double, 2> heard{};
    for (std::size_t ear = 0; ear < 2; ++ear) {
        const double r = std::max(hearing.distance.at(ear), 0.01);
        // Intensity W / (2 pi r^2) over a half-sphere is |p|^2 / (2 rho c).
        const double pressure = std::sqrt(airDensity * soundSpeed * power / (pi * r * r));
        double squared =
            std::norm(pressure * headShadow(frequency, hearing.facing.at(ear), hearing.headRadius));
        // And again off the lid, from the bridge point's mirror image (step 8.2).
        const double way = hearing.lidLength.at(ear);
        if (way > 0.0) {
            const double reflected = std::sqrt(airDensity * soundSpeed * power / (pi * way * way)) *
                                     lidReach(hearing.lidFresnel.at(ear), frequency);
            squared += std::norm(
                reflected * headShadow(frequency, hearing.lidFacing.at(ear), hearing.headRadius));
        }
        heard.at(ear) = std::sqrt(squared);
    }
    return heard;
}

KeyHearing keyHearing(const Listener& listener, const Lid& lid, BoardPoint point,
                      const KeyBridge& bridge, double from, double boardMass, double boardArea,
                      double level) {
    KeyHearing hearing{.from = from,
                       .distance = {},
                       .facing = {},
                       .headRadius = listener.radius,
                       .surfaceMass = bridge.surfaceMass,
                       .rigidity = bridge.rigidity,
                       .boardMass = boardMass,
                       .boardArea = boardArea,
                       .level = level,
                       .perNewton = 1.0};
    const double toX = point.x - listener.head.x;
    const double toY = point.y - listener.head.y;
    const double toZ = -listener.head.z;
    const double away = std::sqrt((toX * toX) + (toY * toY) + (toZ * toZ));
    for (std::size_t ear = 0; ear < 2; ++ear) {
        const ListeningPoint& at = listener.ears.at(ear);
        const double dx = point.x - at.x;
        const double dy = point.y - at.y;
        hearing.distance.at(ear) = std::sqrt((dx * dx) + (dy * dy) + (at.z * at.z));
        // The left ear looks toward -x, the right toward +x.
        const double axis = ear == 0 ? -1.0 : 1.0;
        hearing.facing.at(ear) = away > 0.0 ? axis * toX / away : 0.0;
        const LidReflection off = reflectionOf(lid, point, at);
        hearing.lidLength.at(ear) = off.length;
        hearing.lidFresnel.at(ear) = off.fresnel;
        hearing.lidFacing.at(ear) = facingOf(listener, ear, off.at);
    }
    // About how loud, as a sample, a newton on the bridge is heard: directly, near the middle of
    // the hearing.
    const std::array<double, 2> heard = heardDirectly(hearing, bridge, 1000.0);
    hearing.perNewton = level * std::max(heard[0], heard[1]);
    return hearing;
}

} // namespace pianolab::models
