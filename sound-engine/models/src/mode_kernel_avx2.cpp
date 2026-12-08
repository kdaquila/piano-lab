// The mode kernel (mode_kernel.hpp), built allowed AVX2 (see CMakeLists.txt): only run where the
// CPU has it.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define PIANOLAB_KERNEL_SPACE avx2
#define PIANOLAB_KERNEL_TURN turnAvx2
#define PIANOLAB_KERNEL_DRIVE driveAvx2
#define PIANOLAB_KERNEL_PUSH pushAvx2
#define PIANOLAB_KERNEL_RING ringAvx2
#define PIANOLAB_KERNEL_STRIDE strideAvx2
// NOLINTEND(cppcoreguidelines-macro-usage)
#include "mode_kernel_body.inl"
