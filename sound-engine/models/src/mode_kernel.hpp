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
/// turns by its step, which also holds its decay over a sample. The modes from `heardFrom` on (a
/// multiple of `lanes`) are heard directly: their sines times `left` and `right` are added into
/// `soundLeft` and `soundRight`; and only those before `pushedUntil` (a multiple of `lanes`)
/// are added into `sound`; with `aside`, those heard directly also add their force, their
/// `asideWeight` times their sine, into it, up to `asideUntil` (a multiple of `lanes`): the force
/// the board carries to other strings but doesn't ring with, step 6.6. The first `traced` modes (a multiple of `lanes`) also write
/// their sines before they turn into `trace`, sample by sample: mode `m`'s at sample `i` to
/// `trace[i * traced + m]`.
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
    const float* left = nullptr;
    const float* right = nullptr;
    float* soundLeft = nullptr;
    float* soundRight = nullptr;
    const float* asideWeight = nullptr;
    float* aside = nullptr;                    ///< none, unless set
    std::size_t asideUntil = ~std::size_t{0};  ///< all, unless set
    std::size_t heardFrom = ~std::size_t{0};   ///< none, unless set
    std::size_t pushedUntil = ~std::size_t{0}; ///< all, unless set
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

/// One key's force on the board over `length` samples (see board_sound.hpp): at each sample `i`
/// whose force isn't 0, each of the `count` modes' drive, `drive[i * stride + m]`, takes the
/// force times the key's `shape` there.
struct Push {
    const float* shape = nullptr;
    const float* force = nullptr;
    std::size_t count = 0;
    std::size_t length = 0;
    std::size_t stride = 0;
    float* drive = nullptr;
};

/// The board's modes rung over `length` samples (see board_sound.hpp): `count` of them (a multiple
/// of `lanes`), each a point (`re`, `im`) turned each sample by its pole and pushed by its drive
/// (`drive[i * stride + m]`, cleared as it's taken). Each sample, what they make at each ear,
/// the real part of the gain times the point, is added into `left` and `right`; and while
/// `fading`, with the gains `was...`, into `wasLeft` and `wasRight`. Each sample's sum is
/// taken in order of the modes' groups.
struct Ring {
    float* re = nullptr;
    float* im = nullptr;
    const float* poleRe = nullptr;
    const float* poleIm = nullptr;
    const float* leftRe = nullptr;
    const float* leftIm = nullptr;
    const float* rightRe = nullptr;
    const float* rightIm = nullptr;
    const float* wasLeftRe = nullptr;
    const float* wasLeftIm = nullptr;
    const float* wasRightRe = nullptr;
    const float* wasRightIm = nullptr;
    float* drive = nullptr;
    std::size_t stride = 0;
    std::size_t count = 0;
    std::size_t length = 0;
    bool fading = false;
    float* left = nullptr;
    float* right = nullptr;
    float* wasLeft = nullptr;
    float* wasRight = nullptr;
};

/// One stride of the board that carries the strings' motion between keys (sympathy.hpp): its
/// `count` modes (a multiple of `lanes`), each a point (`re`, `im`), turn by their poles; each of
/// the `pushes` keys that push (`pushing`) adds its force (`force`) times its row of `push` to
/// `re`; and each of the `listeners` keys (`listener`) finds its motion, its row of `sense` times
/// `im`, summed lane by lane and then across them, into `moved`. Rows are `row` floats apart.
struct Stride {
    float* re = nullptr;
    float* im = nullptr;
    const float* poleRe = nullptr;
    const float* poleIm = nullptr;
    std::size_t count = 0;
    std::size_t row = 0;
    const float* push = nullptr;
    const std::size_t* pushing = nullptr;
    const float* force = nullptr;
    std::size_t pushes = 0;
    const float* sense = nullptr;
    const std::size_t* listener = nullptr;
    std::size_t listeners = 0;
    float* moved = nullptr;
};

/// Turns `turn`'s modes with plain code, for any CPU.
void turnPlain(const Turn& turn) noexcept;

/// Turns `turn`'s modes allowed AVX2. Only call it on a CPU that has AVX2.
void turnAvx2(const Turn& turn) noexcept;

/// Works out `drive` with plain code, for any CPU.
void drivePlain(const Drive& drive) noexcept;

/// Works out `drive` allowed AVX2. Only call it on a CPU that has AVX2.
void driveAvx2(const Drive& drive) noexcept;
/// Pushes `push` on the board with plain code, for any CPU; and allowed AVX2.
void pushPlain(const Push& push) noexcept;
void pushAvx2(const Push& push) noexcept;
/// Rings `ring`'s modes with plain code, for any CPU; and allowed AVX2.
void ringPlain(const Ring& ring) noexcept;
void ringAvx2(const Ring& ring) noexcept;
/// Steps `stride` with plain code, and with AVX2.
void stridePlain(const Stride& stride) noexcept;
void strideAvx2(const Stride& stride) noexcept;

} // namespace pianolab::models::kernel
