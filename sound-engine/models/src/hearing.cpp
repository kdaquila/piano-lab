#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/hearing.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>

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

} // namespace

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
        heard.at(ear) =
            pressure * std::abs(headShadow(frequency, hearing.facing.at(ear), hearing.headRadius));
    }
    return heard;
}

KeyHearing keyHearing(const Listener& listener, BoardPoint point, const KeyBridge& bridge,
                      double from, double boardMass, double boardArea, double level) {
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
    }
    // About how loud, as a sample, a newton on the bridge is heard: directly, near the middle of
    // the hearing.
    const std::array<double, 2> heard = heardDirectly(hearing, bridge, 1000.0);
    hearing.perNewton = level * std::max(heard[0], heard[1]);
    return hearing;
}

} // namespace pianolab::models
