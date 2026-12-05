# Physical models of piano keys: strings, hammers, bridge, soundboard. Today: the modal string, the
# hammer that sets its partials, and PianoKey, the variant of every model the keyboard can hold.

add_library(pianolab_models
    src/hammer.cpp
    src/piano_key.cpp
    src/string_key.cpp
    src/stretch_tuning.cpp
)
add_library(pianolab::models ALIAS pianolab_models)
target_include_directories(pianolab_models PUBLIC include)
target_link_libraries(pianolab_models PUBLIC pianolab::engine_core)
pianolab_set_warnings(pianolab_models)

pianolab_add_tests(pianolab_models_tests
    SOURCES tests/string_tests.cpp tests/unison_tests.cpp tests/hammer_tests.cpp
            tests/stretch_tuning_tests.cpp tests/stretch_tests.cpp
    LINK pianolab::models
)

# Its own executable: it replaces the global allocator for the whole program.
pianolab_add_tests(pianolab_models_no_alloc_tests
    SOURCES tests/no_alloc_tests.cpp
    LINK pianolab::models
)
pianolab_count_allocations(pianolab_models_no_alloc_tests)
