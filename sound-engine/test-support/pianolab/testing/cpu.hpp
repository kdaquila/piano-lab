#pragma once

#include <pianolab/engine_core/render_config.hpp>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

/// Asks the CPU which vector instructions it has, for the engine's tests and its benchmark, which
/// run without the audio service (which asks through JUCE). Not part of the engine: the engine is
/// standard C++, which can't ask.
namespace pianolab::testing {

/// True when this CPU, and the operating system, can run AVX2.
inline bool cpuHasAvx2() noexcept {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    // __cpuid's own form: four registers, filled before they're read.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init,modernize-avoid-c-arrays)
    int info[4];
    __cpuid(info, 0);
    if (info[0] < 7) {
        return false;
    }
    __cpuid(info, 1);
    const auto features = static_cast<unsigned>(info[2]);
    constexpr unsigned osSavesVectors = 1U << 27U; // OSXSAVE: the OS saves the wide registers
    constexpr unsigned avx = 1U << 28U;
    if ((features & osSavesVectors) == 0 || (features & avx) == 0) {
        return false;
    }
    constexpr unsigned long long wideRegisters = 0x6ULL; // the XMM and YMM state
    if ((_xgetbv(0) & wideRegisters) != wideRegisters) {
        return false;
    }
    __cpuidex(info, 7, 0);
    constexpr unsigned avx2 = 1U << 5U;
    return (static_cast<unsigned>(info[1]) & avx2) != 0;
#elif defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    return __builtin_cpu_supports("avx2") != 0;
#else
    return false;
#endif
}

/// The widest vector unit this CPU lets the engine use.
inline engine_core::VectorUnit fastestVectorUnit() noexcept {
    return cpuHasAvx2() ? engine_core::VectorUnit::Avx2 : engine_core::VectorUnit::Plain;
}

} // namespace pianolab::testing
