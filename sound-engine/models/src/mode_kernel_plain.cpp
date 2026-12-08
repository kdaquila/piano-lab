// The mode kernel (mode_kernel.hpp), built plain: for any CPU.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define PIANOLAB_KERNEL_SPACE plain
#define PIANOLAB_KERNEL_TURN turnPlain
#define PIANOLAB_KERNEL_DRIVE drivePlain
#define PIANOLAB_KERNEL_PUSH pushPlain
#define PIANOLAB_KERNEL_RING ringPlain
#define PIANOLAB_KERNEL_STRIDE stridePlain
// NOLINTEND(cppcoreguidelines-macro-usage)
#include "mode_kernel_body.inl"
