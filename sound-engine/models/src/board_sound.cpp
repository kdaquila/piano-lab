#include "board_geometry.hpp"
#include "mode_kernel.hpp"

#include <pianolab/models/board_sound.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <map>
#include <numbers>
#include <utility>
#include <vector>

namespace pianolab::models {

namespace {

using Complex = std::complex<double>;

/// Modes are rung in groups this wide, so the compiler can turn them side by side.
constexpr std::size_t lanes = 8;

/// The area of the quadrilateral `a b c d` (in order round it), m^2.
double areaOf(BoardPoint a, BoardPoint b, BoardPoint c, BoardPoint d) noexcept {
    const double twice = ((a.x * b.y) - (b.x * a.y)) + ((b.x * c.y) - (c.x * b.y)) +
                         ((c.x * d.y) - (d.x * c.y)) + ((d.x * a.y) - (a.x * d.y));
    return std::abs(twice) / 2.0;
}

/// The area inside `outline`, m^2.
double areaInside(const std::vector<BoardPoint>& outline) noexcept {
    double twice = 0.0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const BoardPoint a = outline[i];
        const BoardPoint b = outline[(i + 1) % outline.size()];
        twice += (a.x * b.y) - (b.x * a.y);
    }
    return std::abs(twice) / 2.0;
}

/// A fourth-order Butterworth high-pass at `cutoff` hertz, at `sampleRate`: two second-order
/// sections whose Qs are the fourth-order Butterworth's, by the bilinear transform
/// (Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients"). None at or below
/// 0 Hz.
HighPass highPass(double cutoff, double sampleRate) noexcept {
    HighPass filter;
    if (!(cutoff > 0.0) || cutoff >= sampleRate / 2.0) {
        return filter;
    }
    const std::array<double, 2> qs{0.54119610014619701, 1.3065629648763766};
    const double w0 = 2.0 * std::numbers::pi * cutoff / sampleRate;
    for (std::size_t s = 0; s < 2; ++s) {
        const double alpha = std::sin(w0) / (2.0 * qs.at(s));
        const double a0 = 1.0 + alpha;
        const double cosine = std::cos(w0);
        filter.coeffs.at(s) = {(1.0 + cosine) / 2.0 / a0, -(1.0 + cosine) / a0,
                               (1.0 + cosine) / 2.0 / a0, -2.0 * cosine / a0, (1.0 - alpha) / a0};
    }
    return filter;
}

/// `sample` through `filter` for ear `ear`.
float filtered(HighPass& filter, std::size_t ear, float sample) noexcept {
    double x = sample;
    for (std::size_t s = 0; s < 2; ++s) {
        const auto& c = filter.coeffs.at(s);
        auto& z = filter.state.at(ear).at(s);
        const double y = (c[0] * x) + z[0];
        z[0] = (c[1] * x) - (c[3] * y) + z[1];
        z[1] = (c[2] * x) - (c[4] * y);
        x = y;
    }
    return static_cast<float>(x);
}

/// The board's edge, from its mesh: the ends and the middle of every element side no other
/// element shares.
std::vector<BoardPoint> edgeOf(const BoardModes& modes) {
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

} // namespace

BoardSize boardSize(const SoundboardConfig& board, const SoundboardLayout& layout,
                    const BoardModes* modes) {
    const double density = board.spruceDensity;
    BoardSize size;
    if (modes != nullptr && !modes->elements.empty()) {
        for (const auto& element : modes->elements) {
            const BoardPoint a = modes->nodes.at(element[0]);
            const BoardPoint b = modes->nodes.at(element[1]);
            const BoardPoint c = modes->nodes.at(element[2]);
            const BoardPoint d = modes->nodes.at(element[3]);
            const double area = areaOf(a, b, c, d);
            const BoardPoint middle{.x = (a.x + b.x + c.x + d.x) / 4.0,
                                    .y = (a.y + b.y + c.y + d.y) / 4.0};
            const double h = detail::thicknessAt(
                board, detail::distanceToEdge(layout.outline, middle), modes->deepest);
            size.area += area;
            size.mass += density * area * h;
        }
    } else {
        size.area = areaInside(layout.outline);
        size.mass = density * size.area * board.thickness * detail::metresPerMillimetre;
    }
    const double rib = board.ribWidth * board.ribHeight * detail::metresPerMillimetre *
                       detail::metresPerMillimetre;
    for (const Rib& each : layout.ribs) {
        size.mass += density * rib * std::hypot(each.to.x - each.from.x, each.to.y - each.from.y);
    }
    return size;
}

BoardSound makeBoardSound(const BoardModes* modes, const KeyBridges& bridges,
                          const Listener& listener, const Lid& lid, double rimDepth, double level,
                          double silence, double sampleRate) {
    using std::numbers::pi;
    BoardSound sound;
    const std::size_t count =
        modes == nullptr ? 0 : std::min(modes->frequencies.size(), maxRingingModes);
    // Room for the most modes, so taking a new board never makes the audio thread allocate.
    for (auto* values : {&sound.poleRe, &sound.poleIm, &sound.leftRe, &sound.leftIm, &sound.rightRe,
                         &sound.rightIm, &sound.wasLeftRe, &sound.wasLeftIm, &sound.wasRightRe,
                         &sound.wasRightIm, &sound.re, &sound.im}) {
        values->assign(maxRingingModes, 0.0F);
    }
    sound.push.assign(engine_core::keyCount * maxRingingModes, 0.0F);
    sound.drive.assign(boardBlock * maxRingingModes, 0.0F);
    sound.modes = (count + lanes - 1) / lanes * lanes;
    sound.turning = sound.modes;
    sound.level = static_cast<float>(level);
    sound.wasLevel = sound.level;
    sound.fadeLength =
        std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(fadeSeconds * sampleRate)));
    sound.silence = static_cast<float>(silence);
    if (count == 0) {
        return sound;
    }
    // Half an octave under the board's highest mode: what's heard directly keeps its level from
    // there up (a quarter of a decibel down at it), and is gone two octaves under.
    sound.direct = highPass(modes->upTo / std::numbers::sqrt2, sampleRate);

    // The board's patches, each element's middle and area, and each mode's mean shape on it.
    std::vector<Patch> patches;
    patches.reserve(modes->elements.size());
    for (const auto& element : modes->elements) {
        const BoardPoint a = modes->nodes.at(element[0]);
        const BoardPoint b = modes->nodes.at(element[1]);
        const BoardPoint c = modes->nodes.at(element[2]);
        const BoardPoint d = modes->nodes.at(element[3]);
        patches.push_back(
            {.middle = {.x = (a.x + b.x + c.x + d.x) / 4.0, .y = (a.y + b.y + c.y + d.y) / 4.0},
             .area = areaOf(a, b, c, d)});
    }
    // Each patch's way to each ear: how far, and from which side of the head.
    std::array<std::vector<double>, 2> distance;
    std::array<std::vector<double>, 2> facing;
    for (std::size_t ear = 0; ear < 2; ++ear) {
        const ListeningPoint& at = listener.ears.at(ear);
        const double axis = ear == 0 ? -1.0 : 1.0;
        for (const Patch& patch : patches) {
            const double dx = patch.middle.x - at.x;
            const double dy = patch.middle.y - at.y;
            distance.at(ear).push_back(std::sqrt((dx * dx) + (dy * dy) + (at.z * at.z)));
            const double hx = patch.middle.x - listener.head.x;
            const double hy = patch.middle.y - listener.head.y;
            const double hz = listener.head.z;
            const double away = std::sqrt((hx * hx) + (hy * hy) + (hz * hz));
            facing.at(ear).push_back(away > 0.0 ? axis * hx / away : 0.0);
        }
    }
    // Each patch's underside, heard round the rim (step 7.4): the shortest way from the patch
    // along the board to a point of its edge, down the rim and back up outside it, then straight
    // to the ear, and from which side of the head that edge point is. It's the Kirchhoff
    // approximation of a bare board, each face radiating fully; the way round the rim is our own,
    // as no source at hand gives one for a piano.
    const std::vector<BoardPoint> edge = edgeOf(*modes);
    const double rim = 2.0 * rimDepth * detail::metresPerMillimetre;
    std::array<std::vector<double>, 2> around;
    std::array<std::vector<double>, 2> facingAround;
    for (std::size_t ear = 0; ear < 2; ++ear) {
        const ListeningPoint& at = listener.ears.at(ear);
        const double axis = ear == 0 ? -1.0 : 1.0;
        for (const Patch& patch : patches) {
            double shortest = std::numeric_limits<double>::infinity();
            BoardPoint via = patch.middle;
            for (const BoardPoint& point : edge) {
                const double along = std::hypot(point.x - patch.middle.x, point.y - patch.middle.y);
                const double dx = point.x - at.x;
                const double dy = point.y - at.y;
                const double length =
                    along + rim + std::sqrt((dx * dx) + (dy * dy) + (at.z * at.z));
                if (length < shortest) {
                    shortest = length;
                    via = point;
                }
            }
            around.at(ear).push_back(shortest);
            const double hx = via.x - listener.head.x;
            const double hy = via.y - listener.head.y;
            const double hz = listener.head.z;
            const double away = std::sqrt((hx * hx) + (hy * hy) + (hz * hz));
            facingAround.at(ear).push_back(away > 0.0 ? axis * hx / away : 0.0);
        }
    }

    // Each patch's top face off the lid, when it's open (step 8.2): from its mirror image.
    std::array<std::vector<LidReflection>, 2> offLid;
    std::array<std::vector<double>, 2> facingOffLid;
    for (std::size_t ear = 0; ear < 2; ++ear) {
        for (const Patch& patch : patches) {
            const LidReflection way = reflectionOf(lid, patch.middle, listener.ears.at(ear));
            offLid.at(ear).push_back(way);
            facingOffLid.at(ear).push_back(facingOf(listener, ear, way.at));
        }
    }

    const double step = 1.0 / sampleRate;
    const double eta = bridges.empty() ? 0.0 : bridges.front().lossFactor;
    for (std::size_t m = 0; m < count; ++m) {
        const double frequency = modes->frequencies.at(m);
        const double omega = 2.0 * pi * frequency;
        const double fade = eta * omega / 2.0;
        const double turning = omega * std::sqrt(std::max(0.0, 1.0 - (eta * eta / 4.0)));
        const Complex pole = std::exp(Complex{-fade, turning} * step);
        sound.poleRe.at(m) = static_cast<float>(pole.real());
        sound.poleIm.at(m) = static_cast<float>(pole.imag());
        // The Rayleigh integral at the mode's frequency, per unit of its modal velocity.
        const double k = omega / soundSpeed;
        const std::vector<double>& shape = modes->shapes.at(m);
        std::array<Complex, 2> reach{};
        for (std::size_t p = 0; p < patches.size(); ++p) {
            const auto& element = modes->elements.at(p);
            const double mean = (shape.at(element[0]) + shape.at(element[1]) +
                                 shape.at(element[2]) + shape.at(element[3])) /
                                4.0;
            for (std::size_t ear = 0; ear < 2; ++ear) {
                const double r = distance.at(ear).at(p);
                reach.at(ear) += mean * patches[p].area * std::exp(Complex{0.0, -k * r}) / r *
                                 headShadow(frequency, facing.at(ear).at(p), listener.radius);
                const LidReflection& way = offLid.at(ear).at(p);
                if (way.length > 0.0) {
                    reach.at(ear) +=
                        mean * patches[p].area * lidReach(way.fresnel, frequency) *
                        std::exp(Complex{0.0, -k * way.length}) / way.length *
                        headShadow(frequency, facingOffLid.at(ear).at(p), listener.radius);
                }
                // The underside pushes the air the other way (a mesh with no edge has none).
                const double under = around.at(ear).at(p);
                if (std::isfinite(under)) {
                    reach.at(ear) -=
                        mean * patches[p].area * std::exp(Complex{0.0, -k * under}) / under *
                        headShadow(frequency, facingAround.at(ear).at(p), listener.radius);
                }
            }
        }
        // Its modal velocity is the real part of (1 + i fade / turning) times its state, which
        // sums each sample's impulse, F dt.
        const Complex velocity = Complex{1.0, turning > 0.0 ? fade / turning : 0.0} * step;
        const Complex radiates = Complex{0.0, omega * airDensity / (2.0 * pi)};
        const Complex left = radiates * reach[0] * velocity;
        const Complex right = radiates * reach[1] * velocity;
        sound.leftRe.at(m) = static_cast<float>(left.real());
        sound.leftIm.at(m) = static_cast<float>(left.imag());
        sound.rightRe.at(m) = static_cast<float>(right.real());
        sound.rightIm.at(m) = static_cast<float>(right.imag());
        // Each key's push on it.
        for (std::size_t key = 0; key < engine_core::keyCount && key < bridges.size(); ++key) {
            const auto& at = bridges.at(key).modes;
            if (m < at.size()) {
                sound.push.at((key * maxRingingModes) + m) = static_cast<float>(at.at(m).shape);
            }
        }
    }
    sound.wasLeftRe = sound.leftRe;
    sound.wasLeftIm = sound.leftIm;
    sound.wasRightRe = sound.rightRe;
    sound.wasRightIm = sound.rightIm;
    return sound;
}

void excite(BoardSound& board, std::size_t key, std::span<const float> force,
            engine_core::Stereo /*out*/) noexcept {
    const std::size_t count = board.modes;
    if (count == 0 || key >= engine_core::keyCount) {
        return;
    }
    const std::size_t length = std::min(force.size(), boardBlock);
    if (std::ranges::all_of(force.first(length), [](float f) { return f == 0.0F; })) {
        return;
    }
    board.ringing = true;
    const kernel::Push push{.shape = board.push.data() + (key * maxRingingModes),
                            .force = force.data(),
                            .count = count,
                            .length = length,
                            .stride = maxRingingModes,
                            .drive = board.drive.data()};
    if (board.vectorUnit == engine_core::VectorUnit::Avx2) {
        kernel::pushAvx2(push);
    } else {
        kernel::pushPlain(push);
    }
}

namespace {

/// How far through the current fade, 0 to 1, with `left` samples of it still to go.
float through(const BoardSound& board, std::size_t left) noexcept {
    return 1.0F - (static_cast<float>(left) / static_cast<float>(board.fadeLength));
}

} // namespace

void ring(BoardSound& board, engine_core::Stereo out) noexcept {
    const std::size_t length = std::min(out.size(), boardBlock);
    const std::size_t count = board.ringing ? board.turning : 0;
    const bool fading = board.fading > 0;
    // What the modes make at each ear, sample by sample, with the gains and those fading out.
    std::array<float, boardBlock> left{};
    std::array<float, boardBlock> right{};
    std::array<float, boardBlock> wasLeft{};
    std::array<float, boardBlock> wasRight{};
    if (count > 0) {
        const kernel::Ring modes{.re = board.re.data(),
                                 .im = board.im.data(),
                                 .poleRe = board.poleRe.data(),
                                 .poleIm = board.poleIm.data(),
                                 .leftRe = board.leftRe.data(),
                                 .leftIm = board.leftIm.data(),
                                 .rightRe = board.rightRe.data(),
                                 .rightIm = board.rightIm.data(),
                                 .wasLeftRe = board.wasLeftRe.data(),
                                 .wasLeftIm = board.wasLeftIm.data(),
                                 .wasRightRe = board.wasRightRe.data(),
                                 .wasRightIm = board.wasRightIm.data(),
                                 .drive = board.drive.data(),
                                 .stride = maxRingingModes,
                                 .count = count,
                                 .length = length,
                                 .fading = fading,
                                 .left = left.data(),
                                 .right = right.data(),
                                 .wasLeft = wasLeft.data(),
                                 .wasRight = wasRight.data()};
        if (board.vectorUnit == engine_core::VectorUnit::Avx2) {
            kernel::ringAvx2(modes);
        } else {
            kernel::ringPlain(modes);
        }
    }
    for (std::size_t i = 0; i < length; ++i) {
        const float heardLeft = filtered(board.direct, 0, out.left[i]);
        const float heardRight = filtered(board.direct, 1, out.right[i]);
        if (board.fading == 0) {
            out.left[i] = board.level * (heardLeft + left[i]);
            out.right[i] = board.level * (heardRight + right[i]);
            continue;
        }
        --board.fading;
        const float mix = through(board, board.fading);
        const float level = board.wasLevel + ((board.level - board.wasLevel) * mix);
        out.left[i] = level * (heardLeft + wasLeft[i] + ((left[i] - wasLeft[i]) * mix));
        out.right[i] = level * (heardRight + wasRight[i] + ((right[i] - wasRight[i]) * mix));
    }
    if (board.fading == 0 && board.turning > board.modes) {
        // The last board's own modes have faded out.
        std::fill(board.re.begin() + static_cast<std::ptrdiff_t>(board.modes),
                  board.re.begin() + static_cast<std::ptrdiff_t>(board.turning), 0.0F);
        std::fill(board.im.begin() + static_cast<std::ptrdiff_t>(board.modes),
                  board.im.begin() + static_cast<std::ptrdiff_t>(board.turning), 0.0F);
        board.turning = board.modes;
    }
    if (count == 0) {
        return;
    }
    // Has it died away? Each mode's size times its gains, as squares, so no square root a mode.
    float loudest = 0.0F;
    for (std::size_t m = 0; m < board.turning; ++m) {
        float gain = (board.leftRe[m] * board.leftRe[m]) + (board.leftIm[m] * board.leftIm[m]) +
                     (board.rightRe[m] * board.rightRe[m]) + (board.rightIm[m] * board.rightIm[m]);
        if (board.fading > 0) {
            gain += (board.wasLeftRe[m] * board.wasLeftRe[m]) +
                    (board.wasLeftIm[m] * board.wasLeftIm[m]) +
                    (board.wasRightRe[m] * board.wasRightRe[m]) +
                    (board.wasRightIm[m] * board.wasRightIm[m]);
        }
        loudest += ((board.re[m] * board.re[m]) + (board.im[m] * board.im[m])) * gain;
    }
    const float level = std::max(board.level, board.wasLevel);
    if (loudest * level * level < board.silence * board.silence) {
        std::fill_n(board.re.data(), board.turning, 0.0F);
        std::fill_n(board.im.data(), board.turning, 0.0F);
        board.ringing = false;
    }
}

bool isSilent(const BoardSound& board) noexcept {
    return !board.ringing && board.fading == 0;
}

void listen(BoardSound& board, std::span<const bool> keys) noexcept {
    listen(board.sympathy, keys);
}

std::span<const float> motion(const BoardSound& board, std::size_t key) noexcept {
    return motion(board.sympathy, key);
}

void adopt(BoardSound& live, const BoardSound& fresh) noexcept {
    const auto differ = [](const std::vector<float>& a, const std::vector<float>& b) {
        return !std::ranges::equal(a, b);
    };
    const bool changed = live.level != fresh.level || live.modes != fresh.modes ||
                         differ(live.leftRe, fresh.leftRe) || differ(live.leftIm, fresh.leftIm) ||
                         differ(live.rightRe, fresh.rightRe) || differ(live.rightIm, fresh.rightIm);
    if (changed) {
        // What's heard now, partway through any fade, fades out from here.
        const float mix = live.fading > 0 ? through(live, live.fading) : 1.0F;
        const auto blend = [mix](std::vector<float>& was, const std::vector<float>& now) {
            for (std::size_t m = 0; m < was.size() && m < now.size(); ++m) {
                was[m] += (now[m] - was[m]) * mix;
            }
        };
        blend(live.wasLeftRe, live.leftRe);
        blend(live.wasLeftIm, live.leftIm);
        blend(live.wasRightRe, live.rightRe);
        blend(live.wasRightIm, live.rightIm);
        live.wasLevel += (live.level - live.wasLevel) * mix;
        std::ranges::copy(fresh.leftRe, live.leftRe.begin());
        std::ranges::copy(fresh.leftIm, live.leftIm.begin());
        std::ranges::copy(fresh.rightRe, live.rightRe.begin());
        std::ranges::copy(fresh.rightIm, live.rightIm.begin());
        live.level = fresh.level;
        live.fadeLength = fresh.fadeLength;
        live.fading = live.fadeLength;
    }
    // The modes the new board has turn as it says; the last one's others turn on as they did
    // while they fade out.
    std::copy_n(fresh.poleRe.begin(), fresh.modes, live.poleRe.begin());
    std::copy_n(fresh.poleIm.begin(), fresh.modes, live.poleIm.begin());
    std::ranges::copy(fresh.push, live.push.begin());
    if (live.direct.coeffs != fresh.direct.coeffs) {
        // A new cutoff starts from rest: the old state, run through new coefficients, could tick.
        live.direct = fresh.direct;
    }
    live.turning = std::max(live.turning, fresh.modes);
    live.modes = fresh.modes;
    live.silence = fresh.silence;
    live.vectorUnit = fresh.vectorUnit;
    adopt(live.sympathy, fresh.sympathy);
}

} // namespace pianolab::models
