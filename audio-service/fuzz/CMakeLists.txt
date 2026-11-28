# Fuzz targets for everything the audio service parses (docs/security.md, "Fuzz tests"): libFuzzer
# through MSVC's /fsanitize=fuzzer, with AddressSanitizer. Built as programs only by the `fuzz`
# preset, whose build covers just these; `npm run fuzz` builds and runs them.

set(pianolab_fuzzers
    fuzz_pipe
    fuzz_settings
    fuzz_midi
    fuzz_musicxml
)
set(pianolab_fuzz_libraries pianolab::live pianolab::pipe pianolab::settings pianolab::music_io)

if(NOT PIANOLAB_FUZZ)
    # Every other build compiles them too, without linking (libFuzzer supplies main()), so they
    # keep compiling as the code they call changes, and clang-tidy checks them with the rest.
    list(TRANSFORM pianolab_fuzzers APPEND ".cpp" OUTPUT_VARIABLE sources)
    add_library(pianolab_fuzz_sources OBJECT ${sources})
    target_link_libraries(pianolab_fuzz_sources PRIVATE ${pianolab_fuzz_libraries})
    pianolab_set_warnings(pianolab_fuzz_sources)
    return()
endif()

add_custom_target(pianolab_fuzzers)
foreach(name IN LISTS pianolab_fuzzers)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ${pianolab_fuzz_libraries})
    # Brings in libFuzzer, which supplies main().
    target_compile_options(${name} PRIVATE /fsanitize=fuzzer)
    pianolab_set_warnings(${name})
    add_dependencies(pianolab_fuzzers ${name})
endforeach()
