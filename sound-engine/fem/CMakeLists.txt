# Finite elements (step 6.3): banded matrices, the lowest eigenpairs by shift-invert Lanczos, and
# plates' modes. Textbook numerics, knowing nothing of pianos; models/ meshes the soundboard with it.

add_library(pianolab_fem
    src/banded.cpp
    src/eigen.cpp
    src/plate.cpp
)
add_library(pianolab::fem ALIAS pianolab_fem)
target_include_directories(pianolab_fem PUBLIC include)
pianolab_set_warnings(pianolab_fem)

pianolab_add_tests(pianolab_fem_tests
    SOURCES tests/solver_tests.cpp tests/plate_tests.cpp
    LINK pianolab::fem
)
