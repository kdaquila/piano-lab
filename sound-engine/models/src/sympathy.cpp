#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/sympathy.hpp>
#include <pianolab/models/sympathy_path.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace pianolab::models {

namespace {

using Complex = std::complex<double>;
using engine_core::keyCount;

/// Modes are worked in groups this wide, so the compiler can turn them side by side.
constexpr std::size_t lanes = 8;

/// Below this share of the loudest it has been, the board's motion has died away: 120 dB.
constexpr float stillShare = 1e-12F;

/// Below this, a key's smoothing has settled.
constexpr float settled = 1e-30F;

/// One mode of the board as the keys feel it: its frequency and its shape at each key.
struct Felt {
    double frequency = 0.0;
    std::array<double, keyCount> shape{};
};

/// The board's modes as the keys feel them: the solved ones (as many as it rings with, the same
/// at every bridge point that has them), then the stand-ins above them.
std::vector<Felt> feltModes(const KeyBridges& bridges, std::size_t& solved) {
    std::size_t most = 0;
    std::size_t widest = 0;
    for (std::size_t key = 0; key < bridges.size(); ++key) {
        if (bridges[key].modes.size() > most) {
            most = bridges[key].modes.size();
            widest = key;
        }
    }
    solved = std::min({most, maxSympathySolved, maxSympathyModes});
    std::vector<Felt> felt;
    for (std::size_t m = 0; m < solved; ++m) {
        Felt mode{.frequency = bridges[widest].modes[m].frequency, .shape = {}};
        for (std::size_t key = 0; key < bridges.size(); ++key) {
            if (m < bridges[key].modes.size()) {
                mode.shape.at(key) = bridges[key].modes[m].shape;
            }
        }
        felt.push_back(mode);
    }
    const std::size_t diffuse = bridges.front().diffuse.size();
    for (std::size_t m = 0; m < diffuse && felt.size() < maxSympathyModes; ++m) {
        Felt mode{.frequency = bridges.front().diffuse[m].frequency, .shape = {}};
        for (std::size_t key = 0; key < bridges.size(); ++key) {
            if (m < bridges[key].diffuse.size()) {
                mode.shape.at(key) = bridges[key].diffuse[m].shape;
            }
        }
        felt.push_back(mode);
    }
    return felt;
}

/// Runs `x` through `sympathy`'s smoothing with key `key`'s state (transposed direct form II).
float smooth(Sympathy& sympathy, std::size_t key, float x) noexcept {
    auto& state = sympathy.smoothing.at(key);
    for (std::size_t s = 0; s < 3; ++s) {
        const Section& c = sympathy.sections.at(s);
        auto& z = state.at(s);
        const float y = (static_cast<float>(c[0]) * x) + z[0];
        z[0] = (static_cast<float>(c[1]) * x) - (static_cast<float>(c[3]) * y) + z[1];
        z[1] = (static_cast<float>(c[2]) * x) - (static_cast<float>(c[4]) * y);
        x = y;
    }
    return x;
}

/// True when key `key`'s smoothing has settled.
bool isSettled(const Sympathy& sympathy, std::size_t key) noexcept {
    for (const auto& z : sympathy.smoothing.at(key)) {
        if (std::abs(z[0]) > settled || std::abs(z[1]) > settled) {
            return false;
        }
    }
    return true;
}

/// The first stride at or after sample `at`, as an offset from it.
std::size_t firstStride(std::size_t at, std::size_t stride) noexcept {
    return (stride - (at % stride)) % stride;
}

} // namespace

Sympathy makeSympathy(const KeyBridges& bridges, double sampleRate) {
    using std::numbers::pi;
    Sympathy sympathy;
    sympathy.stride = sympathyStride(sampleRate);
    sympathy.sections = sympathySections(sampleRate);
    for (auto* values : {&sympathy.poleRe, &sympathy.poleIm, &sympathy.re, &sympathy.im}) {
        values->assign(maxSympathyModes, 0.0F);
    }
    sympathy.push.assign(keyCount * maxSympathyModes, 0.0F);
    sympathy.sense.assign(keyCount * maxSympathyModes, 0.0F);
    sympathy.ownRe.assign(keyCount * maxSympathySolved, 0.0F);
    sympathy.ownIm.assign(keyCount * maxSympathySolved, 0.0F);
    sympathy.taken.assign(keyCount * maxTaken, 0.0F);
    sympathy.motion.assign(keyCount * motionKept, 0.0F);

    std::size_t solved = 0;
    const std::vector<Felt> felt = feltModes(bridges, solved);
    sympathy.solved = solved;
    sympathy.modes = (felt.size() + lanes - 1) / lanes * lanes;
    const double eta = bridges.front().lossFactor;
    const auto stride = static_cast<double>(sympathy.stride);
    for (std::size_t m = 0; m < felt.size(); ++m) {
        const double omega = 2.0 * pi * felt[m].frequency;
        const double fade = eta * omega / 2.0;
        const double turning = omega * std::sqrt(std::max(0.0, 1.0 - (eta * eta / 4.0)));
        const Complex pole = std::exp(Complex{-fade, turning} * stride / sampleRate);
        sympathy.poleRe.at(m) = static_cast<float>(pole.real());
        sympathy.poleIm.at(m) = static_cast<float>(pole.imag());
        // The state sums each sample's force; its imaginary part, times the sample's length over
        // the mode's turning rate, is its modal displacement (as `BoardSound`'s).
        const double reach = turning > 0.0 ? 1.0 / (sampleRate * turning) : 0.0;
        for (std::size_t key = 0; key < keyCount; ++key) {
            const double shape = felt[m].shape.at(key);
            sympathy.push.at((key * maxSympathyModes) + m) = static_cast<float>(shape * stride);
            sympathy.sense.at((key * maxSympathyModes) + m) = static_cast<float>(shape * reach);
        }
    }
    return sympathy;
}

void take(Sympathy& sympathy, std::size_t key, std::span<const float> force,
          std::span<const float> aside) noexcept {
    if (key >= keyCount || sympathy.modes == 0) {
        return;
    }
    const std::size_t length = std::min(force.size(), engine_core::bodyBlock);
    const std::size_t stride = sympathy.stride;
    float* taken = sympathy.taken.data() + (key * maxTaken);
    std::size_t next = firstStride(sympathy.clock, stride);
    std::size_t d = 0;
    bool any = false;
    for (std::size_t i = 0; i < length; ++i) {
        const float pushing = force[i] + (i < aside.size() ? aside[i] : 0.0F);
        const float smoothed = smooth(sympathy, key, pushing);
        if (i == next) {
            taken[d++] = smoothed;
            any = any || smoothed != 0.0F;
            next += stride;
        }
    }
    sympathy.pushed.at(key) = true;
    sympathy.smoothed.at(key) = true;
    if (any) {
        sympathy.ringing = true;
    }
}

void listen(Sympathy& sympathy, std::span<const bool> keys) noexcept {
    for (std::size_t key = 0; key < keyCount && key < keys.size(); ++key) {
        sympathy.listening.at(key) = keys[key];
    }
}

void carry(Sympathy& sympathy, std::size_t length) noexcept {
    const std::size_t stride = sympathy.stride;
    const std::size_t start = sympathy.clock;
    const std::size_t first = firstStride(start, stride);
    const std::size_t strides = first < length ? ((length - 1 - first) / stride) + 1 : 0;
    const std::size_t count = sympathy.modes;
    const std::size_t solved = sympathy.solved;

    // Keys that pushed before and not over this stretch: their smoothing settles on silence.
    std::array<bool, keyCount> feeding{};
    for (std::size_t key = 0; key < keyCount; ++key) {
        if (!sympathy.smoothed.at(key)) {
            continue;
        }
        if (!sympathy.pushed.at(key)) {
            float* taken = sympathy.taken.data() + (key * maxTaken);
            std::size_t next = first;
            std::size_t d = 0;
            for (std::size_t i = 0; i < length; ++i) {
                const float smoothed = smooth(sympathy, key, 0.0F);
                if (i == next) {
                    taken[d++] = smoothed;
                    next += stride;
                }
            }
            if (isSettled(sympathy, key)) {
                sympathy.smoothing.at(key) = {};
                sympathy.smoothed.at(key) = false;
            }
        }
        feeding.at(key) = true;
    }

    for (std::size_t d = 0; d < strides; ++d) {
        const std::size_t at = start + first + (d * stride);
        std::array<float, keyCount> moved{};
        if (sympathy.ringing && count > 0) {
            // The modes turn a stride, and take this stride's pushes.
            float* re = sympathy.re.data();
            float* im = sympathy.im.data();
            const float* poleRe = sympathy.poleRe.data();
            const float* poleIm = sympathy.poleIm.data();
            for (std::size_t m = 0; m < count; ++m) {
                const float turned = (re[m] * poleRe[m]) - (im[m] * poleIm[m]);
                im[m] = (re[m] * poleIm[m]) + (im[m] * poleRe[m]);
                re[m] = turned;
            }
            for (std::size_t key = 0; key < keyCount; ++key) {
                const float force = feeding.at(key) ? sympathy.taken[(key * maxTaken) + d] : 0.0F;
                const bool own = sympathy.owning.at(key) || force != 0.0F;
                if (force != 0.0F) {
                    const float* push = sympathy.push.data() + (key * maxSympathyModes);
                    for (std::size_t m = 0; m < count; ++m) {
                        re[m] += push[m] * force;
                    }
                }
                if (own && solved > 0) {
                    // Its own share of the solved modes, followed the same way.
                    float* ownRe = sympathy.ownRe.data() + (key * maxSympathySolved);
                    float* ownIm = sympathy.ownIm.data() + (key * maxSympathySolved);
                    const float* push = sympathy.push.data() + (key * maxSympathyModes);
                    for (std::size_t m = 0; m < solved; ++m) {
                        const float turned = (ownRe[m] * poleRe[m]) - (ownIm[m] * poleIm[m]);
                        ownIm[m] = (ownRe[m] * poleIm[m]) + (ownIm[m] * poleRe[m]);
                        ownRe[m] = turned + (push[m] * force);
                    }
                    sympathy.owning.at(key) = true;
                }
            }
            // The motion at each free key's bridge point, less its own share.
            for (std::size_t key = 0; key < keyCount; ++key) {
                if (!sympathy.listening.at(key)) {
                    continue;
                }
                const float* sense = sympathy.sense.data() + (key * maxSympathyModes);
                float sum = 0.0F;
                for (std::size_t m = 0; m < count; ++m) {
                    sum += sense[m] * im[m];
                }
                if (sympathy.owning.at(key)) {
                    const float* ownIm = sympathy.ownIm.data() + (key * maxSympathySolved);
                    for (std::size_t m = 0; m < solved; ++m) {
                        sum -= sense[m] * ownIm[m];
                    }
                }
                moved.at(key) = sum;
            }
        }
        // Filled in sample by sample since the last stride, a straight line to this one.
        for (std::size_t key = 0; key < keyCount; ++key) {
            float* kept = sympathy.motion.data() + (key * motionKept);
            const float from = sympathy.last.at(key);
            const float to = moved.at(key);
            for (std::size_t i = 1; i <= stride; ++i) {
                const std::size_t sample = at + i - stride;
                kept[sample % motionKept] =
                    from + ((to - from) * static_cast<float>(i) / static_cast<float>(stride));
            }
            sympathy.last.at(key) = to;
        }
    }
    sympathy.clock = start + length;
    sympathy.pushed = {};

    // Has it died away?
    if (sympathy.ringing) {
        float size = 0.0F;
        for (std::size_t m = 0; m < count; ++m) {
            size += (sympathy.re[m] * sympathy.re[m]) + (sympathy.im[m] * sympathy.im[m]);
        }
        sympathy.peak = std::max(sympathy.peak, size);
        const bool settling = std::ranges::any_of(sympathy.smoothed, [](bool s) { return s; });
        if (!settling && size <= stillShare * sympathy.peak) {
            std::fill_n(sympathy.re.begin(), count, 0.0F);
            std::fill_n(sympathy.im.begin(), count, 0.0F);
            for (std::size_t key = 0; key < keyCount; ++key) {
                if (sympathy.owning.at(key)) {
                    std::fill_n(sympathy.ownRe.begin() + static_cast<std::ptrdiff_t>(
                                                             key * maxSympathySolved),
                                solved, 0.0F);
                    std::fill_n(sympathy.ownIm.begin() + static_cast<std::ptrdiff_t>(
                                                             key * maxSympathySolved),
                                solved, 0.0F);
                }
            }
            sympathy.owning = {};
            sympathy.ringing = false;
            sympathy.peak = 0.0F;
        }
    }
}

bool motion(const Sympathy& sympathy, std::size_t key, std::span<float> into) noexcept {
    if (key >= keyCount || sympathy.motion.size() < keyCount * motionKept) {
        std::ranges::fill(into, 0.0F);
        return false;
    }
    const float* kept = sympathy.motion.data() + (key * motionKept);
    const std::size_t from = sympathy.clock + motionKept - sympathyDelay;
    bool any = false;
    for (std::size_t i = 0; i < into.size(); ++i) {
        into[i] = kept[(from + i) % motionKept];
        any = any || into[i] != 0.0F;
    }
    return any;
}

bool isQuiet(const Sympathy& sympathy) noexcept {
    return !sympathy.ringing;
}

void adopt(Sympathy& live, const Sympathy& fresh) noexcept {
    const bool same = live.stride == fresh.stride && live.modes == fresh.modes &&
                      live.solved == fresh.solved &&
                      std::ranges::equal(live.poleRe, fresh.poleRe) &&
                      std::ranges::equal(live.poleIm, fresh.poleIm);
    std::ranges::copy(fresh.poleRe, live.poleRe.begin());
    std::ranges::copy(fresh.poleIm, live.poleIm.begin());
    std::ranges::copy(fresh.push, live.push.begin());
    std::ranges::copy(fresh.sense, live.sense.begin());
    live.sections = fresh.sections;
    if (!same) {
        // Another board: its modes start still, and the keys' forces start smoothing afresh.
        std::ranges::fill(live.re, 0.0F);
        std::ranges::fill(live.im, 0.0F);
        std::ranges::fill(live.ownRe, 0.0F);
        std::ranges::fill(live.ownIm, 0.0F);
        live.owning = {};
        live.smoothing = {};
        live.smoothed = {};
        live.ringing = false;
        live.peak = 0.0F;
    }
    live.stride = fresh.stride;
    live.modes = fresh.modes;
    live.solved = fresh.solved;
}

} // namespace pianolab::models
