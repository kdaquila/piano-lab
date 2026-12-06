#pragma once

#include <cstddef>

/// The string's innermost loops, where most of the time the strings take is spent: its modes, each
/// a point turning on a circle, turned a sample at a time and their sound summed; and the drive
/// the stretch puts on its longitudinal modes. They're kept apart, in a form the compiler can
/// vectorise: each of the modes' values in its own array (the cosines together, the sines
/// together, ...), and many modes turned side by side, since no mode waits on another.
///
/// They're built twice from the same source (mode_kernel_body.inl): once plain, for any CPU, and
/// once allowed AVX2 (mode_kernel_avx2.cpp), and `RenderConfig::vectorUnit` says which build runs.
/// Both do the same sums in the same order, so they sound the same, sample for sample.
namespace pianolab::models::kernel {

/// The modes are turned in groups of this many, a whole number of vectors at the widest the CPU
/// may use (AVX2's 8 floats). A key's modes are padded to a whole number of groups.
inline constexpr std::size_t lanes = 8;

/// Modes to turn over `length` samples, each value an array of `count` (a multiple of `lanes`).
/// Each sample, every mode's sound (its weight times its sine) is added into `sound`; then it
/// turns by its step, which also holds its decay over a sample. The first `traced` modes (a
/// multiple of `lanes`) also write their sines before they turn into `trace`, sample by sample:
/// mode `m`'s at sample `i` to `trace[i * traced + m]`.
struct Turn {
    float* cos = nullptr;
    float* sin = nullptr;
    const float* cosStep = nullptr;
    const float* sinStep = nullptr;
    const float* weight = nullptr;
    std::size_t count = 0;
    std::size_t length = 0;
    float* sound = nullptr;
    float* trace = nullptr;
    std::size_t traced = 0;
};

/// The drive the stretch puts on longitudinal mode `k` over `length` samples (see `stretchString`
/// in string_key.cpp): at each sample, the sum over n from `firstPair` to `lastPair` of
/// 2 n (n + k) times partials n and n + k's displacements, written to `driving`. Partial n's
/// displacements are row n - 1 of `rows`, rows `stride` floats apart. Each sample sums its pairs
/// in order of n, from 0.
struct Drive {
    const float* rows = nullptr;
    std::size_t stride = 0;
    std::size_t k = 0;
    std::size_t firstPair = 0;
    std::size_t lastPair = 0;
    std::size_t length = 0;
    float* driving = nullptr;
};

/// Turns `turn`'s modes with plain code, for any CPU.
void turnPlain(const Turn& turn) noexcept;

/// Turns `turn`'s modes allowed AVX2. Only call it on a CPU that has AVX2.
void turnAvx2(const Turn& turn) noexcept;

/// Works out `drive` with plain code, for any CPU.
void drivePlain(const Drive& drive) noexcept;

/// Works out `drive` allowed AVX2. Only call it on a CPU that has AVX2.
void driveAvx2(const Drive& drive) noexcept;

} // namespace pianolab::models::kernel
