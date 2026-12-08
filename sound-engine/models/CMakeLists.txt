# Physical models of piano keys: strings, hammers, bridge, soundboard. Today: the modal string, the
# hammer that sets its partials, and PianoKey, the variant of every model the keyboard can hold.

add_library(pianolab_models
    src/board_sound.cpp
    src/directivity.cpp
    src/bridge_mobility.cpp
    src/hammer.cpp
    src/hearing.cpp
    src/key_bridge.cpp
    src/mode_kernel_avx2.cpp
    src/mode_kernel_plain.cpp
    src/piano_key.cpp
    src/soundboard.cpp
    src/soundboard_modes.cpp
    src/string_key.cpp
    src/stretch_tuning.cpp
    src/sympathy.cpp
)
add_library(pianolab::models ALIAS pianolab_models)
target_include_directories(pianolab_models PUBLIC include)
target_link_libraries(pianolab_models PUBLIC pianolab::engine_core pianolab::fem)
pianolab_set_warnings(pianolab_models)

# The mode kernel's AVX2 build (mode_kernel.hpp). Only this file may use AVX2: the engine runs it
# only when told the CPU has it (RenderConfig::vectorUnit). No /fp:contract, so it does the same
# sums as the plain build, rounded alike, and sounds the same.
if(MSVC)
    set_source_files_properties(src/mode_kernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
else()
    set_source_files_properties(src/mode_kernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-ffp-contract=off")
endif()

pianolab_add_tests(pianolab_models_tests
    SOURCES tests/string_tests.cpp tests/directivity_tests.cpp tests/unison_tests.cpp tests/hammer_tests.cpp
            tests/stretch_tuning_tests.cpp tests/stretch_tests.cpp tests/vector_unit_tests.cpp
            tests/soundboard_tests.cpp tests/soundboard_modes_tests.cpp
            tests/bridge_mobility_tests.cpp tests/board_sound_tests.cpp tests/sympathy_tests.cpp
    LINK pianolab::models
)
if(TARGET pianolab_models_tests)
    # The CPU check (test-support/pianolab/testing/cpu.hpp), for the vector-unit tests.
    target_include_directories(pianolab_models_tests PRIVATE
        "${PROJECT_SOURCE_DIR}/sound-engine/test-support")
endif()

# Its own executable: it replaces the global allocator for the whole program.
pianolab_add_tests(pianolab_models_no_alloc_tests
    SOURCES tests/no_alloc_tests.cpp
    LINK pianolab::models
)
pianolab_count_allocations(pianolab_models_no_alloc_tests)
