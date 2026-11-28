# AddressSanitizer for the whole build, dependencies included.
#
# It has to be global: MSVC refuses to link code built with and without ASan when both use
# standard containers (the "annotate_vector" mismatch), so every target gets the same flag.
# Included before any dependency is added, so the directory-wide options reach them too.

if(PIANOLAB_FUZZ AND NOT PIANOLAB_ASAN)
    message(FATAL_ERROR "PIANOLAB_FUZZ needs PIANOLAB_ASAN: fuzzing finds memory errors through it.")
endif()
if(PIANOLAB_FUZZ AND NOT MSVC)
    message(FATAL_ERROR "PIANOLAB_FUZZ is set up for MSVC only so far.")
endif()

if(NOT PIANOLAB_ASAN)
    return()
endif()

if(MSVC)
    # MSVC refuses /fsanitize=address together with the /RTC1 runtime checks that CMake's Debug
    # flags add, so drop those checks: ASan covers more anyway.
    foreach(lang C CXX)
        string(REGEX REPLACE "/RTC[1csu]+" "" CMAKE_${lang}_FLAGS_DEBUG "${CMAKE_${lang}_FLAGS_DEBUG}")
    endforeach()
    add_compile_options(/fsanitize=address /Zi)
    if(PIANOLAB_FUZZ)
        # Coverage for libFuzzer in every target, dependencies included, so the fuzzer sees which
        # paths an input reaches inside JUCE, glaze and toml++ too. Only fuzz targets can link
        # with it, since libFuzzer supplies the counters' runtime: the fuzz preset builds just those.
        add_compile_options(
            /fsanitize-coverage=inline-8bit-counters
            /fsanitize-coverage=edge
            /fsanitize-coverage=trace-cmp
            /fsanitize-coverage=trace-div)
    endif()
    # Edit-and-continue and incremental linking are incompatible with ASan.
    add_link_options(/INCREMENTAL:NO /DEBUG)
else()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()
