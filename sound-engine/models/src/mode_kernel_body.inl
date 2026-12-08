// The body of the mode kernel (mode_kernel.hpp), built once for each vector unit. The file that
// includes it defines PIANOLAB_KERNEL_SPACE, the namespace this build's code lives in, and
// PIANOLAB_KERNEL_TURN, PIANOLAB_KERNEL_DRIVE, PIANOLAB_KERNEL_PUSH and PIANOLAB_KERNEL_RING, its
// entry points' names.
//
// Every function here lives in that namespace, so the two builds share no symbol. That matters:
// the linker keeps one copy of an inline function defined in both, and it could keep the AVX2
// build's in the plain one. For the same reason this code calls nothing from a header (no
// std::min, no std::array): only plain loops over plain arrays, which is also what the compiler
// vectorises best.

#include "mode_kernel.hpp"

#include <cstddef>

#if !defined(PIANOLAB_KERNEL_SPACE) || !defined(PIANOLAB_KERNEL_TURN) ||                          \
    !defined(PIANOLAB_KERNEL_DRIVE) || !defined(PIANOLAB_KERNEL_PUSH) || !defined(PIANOLAB_KERNEL_RING)
#error "Define PIANOLAB_KERNEL_SPACE and the entry points' names first"
#endif

namespace pianolab::models::kernel {
namespace PIANOLAB_KERNEL_SPACE {
namespace {

/// The most modes turned together: four vectors of AVX2, enough independent work that the CPU
/// never waits on one step of a mode before the next (each multiply-add takes a few cycles to
/// finish, and it can start two a cycle).
constexpr std::size_t widest = 4 * lanes;

/// Folds `heard`'s first `Width` values in half, then half again, until their sum is in
/// `heard[0]`. Always in this order, so every build sums alike.
template <std::size_t Width> void fold(float* heard) noexcept {
    if constexpr (Width > 1) {
        constexpr std::size_t half = Width / 2;
        for (std::size_t l = 0; l < half; ++l) {
            heard[l] += heard[l + half];
        }
        fold<half>(heard);
    }
}

/// Turns the `Width` modes from `first` on over the whole `turn`: with `Trace`, writing their sines
/// into its trace too; with `Push`, adding their force into its sound; with `Heard`, adding what's
/// heard of them directly into its two channels.
template <std::size_t Width, bool Trace, bool Push, bool Heard>
void turnGroup(const Turn& turn, std::size_t first) noexcept {
    // Plain arrays, not std::array: see the top of this file. Each set fully before it's read.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    float c[Width];
    float s[Width];
    float cs[Width];
    float ss[Width];
    float w[Width];
    float heard[Width];
    float wl[Width];
    float wr[Width];
    float heardLeft[Width];
    float heardRight[Width];
    float wa[Width];
    float pushedAside[Width];
    // NOLINTEND(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    for (std::size_t l = 0; l < Width; ++l) {
        c[l] = turn.cos[first + l];
        s[l] = turn.sin[first + l];
        cs[l] = turn.cosStep[first + l];
        ss[l] = turn.sinStep[first + l];
        if constexpr (Push) {
            w[l] = turn.weight[first + l];
        }
        if constexpr (Heard) {
            wl[l] = turn.left[first + l];
            wr[l] = turn.right[first + l];
            wa[l] = turn.aside != nullptr ? turn.asideWeight[first + l] : 0.0F;
        }
    }
    for (std::size_t i = 0; i < turn.length; ++i) {
        if constexpr (Trace) {
            float* at = turn.trace + (i * turn.traced) + first;
            for (std::size_t l = 0; l < Width; ++l) {
                at[l] = s[l];
            }
        }
        if constexpr (Heard) {
            for (std::size_t l = 0; l < Width; ++l) {
                heardLeft[l] = wl[l] * s[l];
                heardRight[l] = wr[l] * s[l];
            }
            fold<Width>(heardLeft);
            fold<Width>(heardRight);
            turn.soundLeft[i] += heardLeft[0];
            turn.soundRight[i] += heardRight[0];
            if (turn.aside != nullptr) {
                for (std::size_t l = 0; l < Width; ++l) {
                    pushedAside[l] = wa[l] * s[l];
                }
                fold<Width>(pushedAside);
                turn.aside[i] += pushedAside[0];
            }
        }
        if constexpr (Push) {
            for (std::size_t l = 0; l < Width; ++l) {
                heard[l] = w[l] * s[l];
            }
            fold<Width>(heard);
            turn.sound[i] += heard[0];
        }
        // Turn each point by one sample's step.
        for (std::size_t l = 0; l < Width; ++l) {
            const float turned = (c[l] * cs[l]) - (s[l] * ss[l]);
            s[l] = (s[l] * cs[l]) + (c[l] * ss[l]);
            c[l] = turned;
        }
    }
    for (std::size_t l = 0; l < Width; ++l) {
        turn.cos[first + l] = c[l];
        turn.sin[first + l] = s[l];
    }
}

template <bool Trace, bool Push, bool Heard>
void turnAll(const Turn& turn, std::size_t first, std::size_t end) noexcept {
    for (; first + widest <= end; first += widest) {
        turnGroup<widest, Trace, Push, Heard>(turn, first);
    }
    for (; first < end; first += lanes) {
        turnGroup<lanes, Trace, Push, Heard>(turn, first);
    }
}

/// `at` held between `first` and `end`.
constexpr std::size_t within(std::size_t at, std::size_t first, std::size_t end) noexcept {
    return at < first ? first : (at > end ? end : at);
}

/// Turns the modes from `first` to `end`: those before `turn.heardFrom` only pushing, those from
/// `turn.pushedUntil` on only heard, and those between both.
template <bool Trace> void turnSome(const Turn& turn, std::size_t first, std::size_t end) noexcept {
    const std::size_t heard = within(turn.heardFrom, first, end);
    const std::size_t pushed = within(turn.pushedUntil, heard, end);
    turnAll<Trace, true, false>(turn, first, heard);
    turnAll<Trace, true, true>(turn, heard, pushed);
    turnAll<Trace, false, true>(turn, pushed, end);
}

/// Works out `Width` samples of `drive` from `first` on: each sample's sum is kept apart while
/// every pair adds to it, and written once.
template <std::size_t Width> void driveSamples(const Drive& drive, std::size_t first) noexcept {
    float sum[Width] = {}; // NOLINT(modernize-avoid-c-arrays): see the top of this file
    for (std::size_t n = drive.firstPair; n <= drive.lastPair; ++n) {
        const auto factor = static_cast<float>(2.0 * static_cast<double>((n + drive.k) * n));
        const float* one = drive.rows + ((n + drive.k - 1) * drive.stride) + first;
        const float* other = drive.rows + ((n - 1) * drive.stride) + first;
        for (std::size_t l = 0; l < Width; ++l) {
            sum[l] += factor * one[l] * other[l];
        }
    }
    for (std::size_t l = 0; l < Width; ++l) {
        drive.driving[first + l] = sum[l];
    }
}

/// Pushes the `Width` modes from `first` on (see `Push`).
template <std::size_t Width> void pushGroup(const Push& push, std::size_t first) noexcept {
    float shape[Width]; // NOLINT: see the top of this file; set before it's read
    for (std::size_t l = 0; l < Width; ++l) {
        shape[l] = push.shape[first + l];
    }
    for (std::size_t i = 0; i < push.length; ++i) {
        const float f = push.force[i];
        if (f == 0.0F) {
            continue;
        }
        float* drive = push.drive + (i * push.stride) + first;
        for (std::size_t l = 0; l < Width; ++l) {
            drive[l] += shape[l] * f;
        }
    }
}

/// Rings the `Width` modes from `first` on (see `Ring`), adding what they make into its sums;
/// with `Fading`, what they make with the gains fading out too.
template <std::size_t Width, bool Fading> void ringGroup(const Ring& ring, std::size_t first) noexcept {
    // Plain arrays, not std::array: see the top of this file. Each set fully before it's read.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    float re[Width];
    float im[Width];
    float pr[Width];
    float pi[Width];
    float lr[Width];
    float li[Width];
    float rr[Width];
    float ri[Width];
    float wlr[Width];
    float wli[Width];
    float wrr[Width];
    float wri[Width];
    float left[Width];
    float right[Width];
    float wasLeft[Width];
    float wasRight[Width];
    // NOLINTEND(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    for (std::size_t l = 0; l < Width; ++l) {
        re[l] = ring.re[first + l];
        im[l] = ring.im[first + l];
        pr[l] = ring.poleRe[first + l];
        pi[l] = ring.poleIm[first + l];
        lr[l] = ring.leftRe[first + l];
        li[l] = ring.leftIm[first + l];
        rr[l] = ring.rightRe[first + l];
        ri[l] = ring.rightIm[first + l];
        if constexpr (Fading) {
            wlr[l] = ring.wasLeftRe[first + l];
            wli[l] = ring.wasLeftIm[first + l];
            wrr[l] = ring.wasRightRe[first + l];
            wri[l] = ring.wasRightIm[first + l];
        }
    }
    for (std::size_t i = 0; i < ring.length; ++i) {
        float* drive = ring.drive + (i * ring.stride) + first;
        for (std::size_t l = 0; l < Width; ++l) {
            const float turnedRe = (re[l] * pr[l]) - (im[l] * pi[l]) + drive[l];
            const float turnedIm = (im[l] * pr[l]) + (re[l] * pi[l]);
            re[l] = turnedRe;
            im[l] = turnedIm;
            drive[l] = 0.0F;
            left[l] = (lr[l] * turnedRe) - (li[l] * turnedIm);
            right[l] = (rr[l] * turnedRe) - (ri[l] * turnedIm);
            if constexpr (Fading) {
                wasLeft[l] = (wlr[l] * turnedRe) - (wli[l] * turnedIm);
                wasRight[l] = (wrr[l] * turnedRe) - (wri[l] * turnedIm);
            }
        }
        fold<Width>(left);
        fold<Width>(right);
        ring.left[i] += left[0];
        ring.right[i] += right[0];
        if constexpr (Fading) {
            fold<Width>(wasLeft);
            fold<Width>(wasRight);
            ring.wasLeft[i] += wasLeft[0];
            ring.wasRight[i] += wasRight[0];
        }
    }
    for (std::size_t l = 0; l < Width; ++l) {
        ring.re[first + l] = re[l];
        ring.im[first + l] = im[l];
    }
}

template <bool Fading> void ringAll(const Ring& ring) noexcept {
    std::size_t first = 0;
    for (; first + widest <= ring.count; first += widest) {
        ringGroup<widest, Fading>(ring, first);
    }
    for (; first < ring.count; first += lanes) {
        ringGroup<lanes, Fading>(ring, first);
    }
}

} // namespace
} // namespace PIANOLAB_KERNEL_SPACE

void PIANOLAB_KERNEL_TURN(const Turn& turn) noexcept {
    PIANOLAB_KERNEL_SPACE::turnSome<true>(turn, 0, turn.traced);
    PIANOLAB_KERNEL_SPACE::turnSome<false>(turn, turn.traced, turn.count);
}

void PIANOLAB_KERNEL_DRIVE(const Drive& drive) noexcept {
    constexpr std::size_t widest = PIANOLAB_KERNEL_SPACE::widest;
    std::size_t first = 0;
    for (; first + widest <= drive.length; first += widest) {
        PIANOLAB_KERNEL_SPACE::driveSamples<widest>(drive, first);
    }
    for (; first < drive.length; ++first) {
        PIANOLAB_KERNEL_SPACE::driveSamples<1>(drive, first);
    }
}

void PIANOLAB_KERNEL_PUSH(const Push& push) noexcept {
    constexpr std::size_t widest = PIANOLAB_KERNEL_SPACE::widest;
    std::size_t first = 0;
    for (; first + widest <= push.count; first += widest) {
        PIANOLAB_KERNEL_SPACE::pushGroup<widest>(push, first);
    }
    for (; first < push.count; first += lanes) {
        PIANOLAB_KERNEL_SPACE::pushGroup<lanes>(push, first);
    }
}

void PIANOLAB_KERNEL_RING(const Ring& ring) noexcept {
    if (ring.fading) {
        PIANOLAB_KERNEL_SPACE::ringAll<true>(ring);
    } else {
        PIANOLAB_KERNEL_SPACE::ringAll<false>(ring);
    }
}

} // namespace pianolab::models::kernel
