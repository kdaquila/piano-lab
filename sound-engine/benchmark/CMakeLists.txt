# The voice-cost benchmark (step 1.3): how long the sound engine takes to render ringing strings.
# Run optimised by npm run benchmark and the quality gate (scripts/audio/benchmark.ts); the dev
# build compiles it too, so it's linted with everything else.

add_executable(pianolab_voice_benchmark src/voice_benchmark.cpp)
target_link_libraries(pianolab_voice_benchmark PRIVATE pianolab::models)
# The CPU check (header only): the benchmark times the vector unit the CPU has, as the audio service
# would use.
target_include_directories(pianolab_voice_benchmark PRIVATE "${PROJECT_SOURCE_DIR}/sound-engine/test-support")
pianolab_set_warnings(pianolab_voice_benchmark)
