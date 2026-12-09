#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/key_bridge.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/sympathy.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

namespace pianolab::models {

namespace {

using Complex = std::complex<double>;
using engine_core::keyCount;

/// One key's partial that takes part: where it is, and its frequency.
struct Partial {
    double frequency = 0.0;
    std::size_t key = 0;
    std::size_t number = 0;
};

/// The board's displacement at bridge point `r` per newton at `s`, at `frequency` hertz, over the
/// modes both feel: the solved ones and the stand-ins above them.
Complex across(const KeyBridge& r, const KeyBridge& s, double frequency) noexcept {
    using std::numbers::pi;
    const double omega = 2.0 * pi * frequency;
    Complex sum{0.0, 0.0};
    for (const auto& [here, there] :
         {std::pair{&r.modes, &s.modes}, std::pair{&r.diffuse, &s.diffuse}}) {
        const std::size_t count = std::min(here->size(), there->size());
        for (std::size_t m = 0; m < count; ++m) {
            const double w = 2.0 * pi * (*here)[m].frequency;
            const double eta = (*here)[m].lossFactor;
            sum += (*here)[m].shape * (*there)[m].shape /
                   Complex{(w * w) - (omega * omega), eta * w * omega};
        }
    }
    return sum;
}

} // namespace

Sympathy makeSympathy(std::span<const StringKey* const> keys, const KeyBridges& bridges,
                      double sampleRate) {
    using std::numbers::pi;
    Sympathy sympathy;
    sympathy.first.assign((keyCount * maxModes) + 1, 0);
    sympathy.couplings.assign(maxCouplings, Coupling{});
    for (auto* values :
         {&sympathy.turn, &sympathy.held, &sympathy.let, &sympathy.re, &sympathy.im}) {
        values->assign(keyCount * maxKeyModes, 0.0F);
    }
    sympathy.sharedTurn.assign(keyCount * maxModes, 0.0F);
    sympathy.sharedDecay.assign(keyCount * maxModes, 0.0F);
    sympathy.drive.assign(keyCount * maxModes * driveTerms, 0.0F);

    // Every partial that takes part, lowest first.
    std::vector<Partial> all;
    for (std::size_t key = 0; key < keyCount && key < keys.size(); ++key) {
        const StringKey* string = keys[key];
        if (string == nullptr) {
            continue;
        }
        const StringCoeffs& coeffs = string->coeffs;
        const SympathyCoeffs& own = coeffs.sympathy;
        const std::size_t partials = std::min(own.partials, coeffs.modeCount);
        sympathy.partials.at(key) = partials;
        sympathy.strings.at(key) = coeffs.strings;
        for (std::size_t i = 0; i < partials * coeffs.strings; ++i) {
            const ModeCoeffs& mode = coeffs.modes.at(i);
            const std::size_t at = (key * maxKeyModes) + i;
            sympathy.turn.at(at) = std::atan2(mode.sinStep, mode.cosStep);
            sympathy.held.at(at) = -std::log(std::max(mode.heldDecay, 1e-30F));
            sympathy.let.at(at) = -std::log(std::max(mode.releasedDecay, 1e-30F));
        }
        for (std::size_t n = 0; n < partials; ++n) {
            sympathy.sharedTurn.at((key * maxModes) + n) = own.turn.at(n);
            sympathy.sharedDecay.at((key * maxModes) + n) = own.decay.at(n);
            if (own.push.at(n) != 0.0F) {
                all.push_back(
                    {.frequency = static_cast<double>(own.turn.at(n)) * sampleRate / (2.0 * pi),
                     .key = key,
                     .number = n});
            }
        }
    }
    std::ranges::sort(all, {}, &Partial::frequency);

    // Each partial is pushed by the other keys' partials within reach of it.
    const double near = sympathyReach * sampleRate;
    std::size_t count = 0;
    std::size_t low = 0;
    std::vector<std::vector<Coupling>> found(keyCount * maxModes);
    for (const Partial& to : all) {
        while (low < all.size() && all[low].frequency < to.frequency - near) {
            ++low;
        }
        const double push = keys[to.key]->coeffs.sympathy.push.at(to.number);
        for (std::size_t j = low; j < all.size() && all[j].frequency <= to.frequency + near; ++j) {
            const Partial& from = all[j];
            if (from.key == to.key || count == maxCouplings) {
                continue;
            }
            // Its force, -i w z for each unison mode z (a mode's force is w times its sine), moves
            // the bridge point by X times it; the co-turning half of that pushes the partial.
            const StringCoeffs& sender = keys[from.key]->coeffs;
            const double weight = sender.modes.at(from.number * sender.strings).weight;
            const Complex k = push * Complex{0.0, -0.5} * weight *
                              across(bridges.at(to.key), bridges.at(from.key), from.frequency);
            found.at((to.key * maxModes) + to.number)
                .push_back({.key = static_cast<std::uint16_t>(from.key),
                            .partial = static_cast<std::uint16_t>(from.number),
                            .re = static_cast<float>(k.real()),
                            .im = static_cast<float>(k.imag())});
            ++count;
        }
    }
    std::size_t at = 0;
    for (std::size_t slot = 0; slot < found.size(); ++slot) {
        sympathy.first.at(slot) = static_cast<std::uint32_t>(at);
        for (const Coupling& coupling : found[slot]) {
            sympathy.couplings.at(at++) = coupling;
        }
    }
    sympathy.first.back() = static_cast<std::uint32_t>(at);
    return sympathy;
}

void share(Sympathy& sympathy, std::size_t index, const StringKey& key) noexcept {
    if (index >= keyCount || sympathy.re.size() < keyCount * maxKeyModes) {
        return;
    }
    const StringState& state = key.state;
    const bool sounding = !isSilent(key);
    sympathy.sounding.at(index) = sounding;
    sympathy.released.at(index) = state.released;
    if (!sounding) {
        return;
    }
    const std::size_t modes = sympathy.partials.at(index) * sympathy.strings.at(index);
    const std::size_t rung = std::min(modes, state.soundingModes);
    float* re = sympathy.re.data() + (index * maxKeyModes);
    float* im = sympathy.im.data() + (index * maxKeyModes);
    for (std::size_t i = 0; i < rung; ++i) {
        re[i] = state.modes.at(i).cos;
        im[i] = state.modes.at(i).sin;
    }
    std::fill(re + rung, re + modes, 0.0F);
    std::fill(im + rung, im + modes, 0.0F);
}

void listen(Sympathy& sympathy, std::span<const bool> keys) noexcept {
    if (sympathy.drive.size() < keyCount * maxModes * driveTerms) {
        return;
    }
    const auto sounding = static_cast<std::size_t>(std::ranges::count(sympathy.sounding, true));
    for (std::size_t key = 0; key < keyCount; ++key) {
        // Pushed only by another key that sounds.
        const bool free =
            key < keys.size() && keys[key] && sounding > (sympathy.sounding.at(key) ? 1U : 0U);
        sympathy.listening.at(key) = free;
        sympathy.driven.at(key) = false;
        if (!free) {
            continue;
        }
        bool any = false;
        float* drive = sympathy.drive.data() + (key * maxModes * driveTerms);
        for (std::size_t n = 0; n < sympathy.partials.at(key); ++n) {
            const std::size_t slot = (key * maxModes) + n;
            const float turn = sympathy.sharedTurn[slot];
            const float decay = sympathy.sharedDecay[slot];
            // A + B t + C t^2: each sender's mode, carried on at its own pace, in the partial's
            // own turning, to second order in the stretch's time.
            float aRe = 0.0F;
            float aIm = 0.0F;
            float bRe = 0.0F;
            float bIm = 0.0F;
            float cRe = 0.0F;
            float cIm = 0.0F;
            for (std::uint32_t c = sympathy.first[slot]; c < sympathy.first[slot + 1]; ++c) {
                const Coupling& from = sympathy.couplings[c];
                if (!sympathy.sounding[from.key]) {
                    continue;
                }
                const std::size_t strings = sympathy.strings[from.key];
                const bool let = sympathy.released[from.key];
                const std::size_t first = (from.key * maxKeyModes) + (from.partial * strings);
                for (std::size_t e = 0; e < strings; ++e) {
                    const std::size_t i = first + e;
                    const float zRe = sympathy.re[i];
                    const float zIm = sympathy.im[i];
                    const float tRe = (from.re * zRe) - (from.im * zIm);
                    const float tIm = (from.re * zIm) + (from.im * zRe);
                    const float dRe = decay - (let ? sympathy.let[i] : sympathy.held[i]);
                    const float dIm = sympathy.turn[i] - turn;
                    const float uRe = (tRe * dRe) - (tIm * dIm);
                    const float uIm = (tRe * dIm) + (tIm * dRe);
                    aRe += tRe;
                    aIm += tIm;
                    bRe += uRe;
                    bIm += uIm;
                    cRe += 0.5F * ((uRe * dRe) - (uIm * dIm));
                    cIm += 0.5F * ((uRe * dIm) + (uIm * dRe));
                }
            }
            float* terms = drive + (n * driveTerms);
            terms[0] = aRe;
            terms[1] = aIm;
            terms[2] = bRe;
            terms[3] = bIm;
            terms[4] = cRe;
            terms[5] = cIm;
            any = any || aRe != 0.0F || aIm != 0.0F;
        }
        sympathy.driven.at(key) = any;
    }
}

std::span<const float> motion(const Sympathy& sympathy, std::size_t index) noexcept {
    if (index >= keyCount || !sympathy.driven.at(index)) {
        return {};
    }
    return std::span(sympathy.drive)
        .subspan(index * maxModes * driveTerms, sympathy.partials.at(index) * driveTerms);
}

void adopt(Sympathy& live, const Sympathy& fresh) noexcept {
    const auto take = [](auto& to, const auto& from) {
        if (to.size() == from.size()) {
            std::ranges::copy(from, to.begin());
        }
    };
    take(live.first, fresh.first);
    take(live.couplings, fresh.couplings);
    take(live.turn, fresh.turn);
    take(live.held, fresh.held);
    take(live.let, fresh.let);
    take(live.sharedTurn, fresh.sharedTurn);
    take(live.sharedDecay, fresh.sharedDecay);
    live.partials = fresh.partials;
    live.strings = fresh.strings;
}

} // namespace pianolab::models
