// The body of the mode kernel (mode_kernel.hpp), built once for each vector unit. The file that
// includes it defines PIANOLAB_KERNEL_SPACE, the namespace this build's code lives in, and
// PIANOLAB_KERNEL_TURN and PIANOLAB_KERNEL_DRIVE, its entry points' names.
//
// Every function here lives in that namespace, so the two builds share no symbol. That matters:
// the linker keeps one copy of an inline function defined in both, and it could keep the AVX2
// build's in the plain one. For the same reason this code calls nothing from a header (no
// std::min, no std::array): only plain loops over plain arrays, which is also what the compiler
// vectorises best.

#include "mode_kernel.hpp"

#include <cstddef>

#if !defined(PIANOLAB_KERNEL_SPACE) || !defined(PIANOLAB_KERNEL_TURN) || !defined(PIANOLAB_KERNEL_DRIVE)
#error "Define PIANOLAB_KERNEL_SPACE, PIANOLAB_KERNEL_TURN and PIANOLAB_KERNEL_DRIVE first"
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

/// Turns the `Width` modes from `first` on over the whole `turn`; with `Trace`, writing their sines
/// into its trace too.
template <std::size_t Width, bool Trace>
void turnGroup(const Turn& turn, std::size_t first) noexcept {
    // Plain arrays, not std::array: see the top of this file. Each set fully before it's read.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    float c[Width];
    float s[Width];
    float cs[Width];
    float ss[Width];
    float w[Width];
    float heard[Width];
    // NOLINTEND(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    for (std::size_t l = 0; l < Width; ++l) {
        c[l] = turn.cos[first + l];
        s[l] = turn.sin[first + l];
        cs[l] = turn.cosStep[first + l];
        ss[l] = turn.sinStep[first + l];
        w[l] = turn.weight[first + l];
    }
    for (std::size_t i = 0; i < turn.length; ++i) {
        for (std::size_t l = 0; l < Width; ++l) {
            heard[l] = w[l] * s[l];
        }
        if constexpr (Trace) {
            float* at = turn.trace + (i * turn.traced) + first;
            for (std::size_t l = 0; l < Width; ++l) {
                at[l] = s[l];
            }
        }
        fold<Width>(heard);
        turn.sound[i] += heard[0];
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

template <bool Trace> void turnAll(const Turn& turn, std::size_t first, std::size_t end) noexcept {
    for (; first + widest <= end; first += widest) {
        turnGroup<widest, Trace>(turn, first);
    }
    for (; first < end; first += lanes) {
        turnGroup<lanes, Trace>(turn, first);
    }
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

} // namespace
} // namespace PIANOLAB_KERNEL_SPACE

void PIANOLAB_KERNEL_TURN(const Turn& turn) noexcept {
    PIANOLAB_KERNEL_SPACE::turnAll<true>(turn, 0, turn.traced);
    PIANOLAB_KERNEL_SPACE::turnAll<false>(turn, turn.traced, turn.count);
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

} // namespace pianolab::models::kernel
