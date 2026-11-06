# Voice and output blocks: dynamics, filters/EQ, effects and mixers (Nord module ports).
# Included from the top-level CMakeLists.txt after syd_core and enable_testing().

target_sources(syd_core PRIVATE
    src/core/dynamics.cpp
    src/core/filters.cpp
    src/core/effects.cpp)

# Bit-exactness tests against the reference vectors in tests/vectors/voice_output/.
add_executable(syd_voice_output_tests tests/voice_output_tests.cpp)
target_link_libraries(syd_voice_output_tests PRIVATE syd_core)
target_compile_definitions(syd_voice_output_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME voice_output_tests COMMAND syd_voice_output_tests)

# CPU cost per module instance (not a test): build/syd_voice_output_bench
add_executable(syd_voice_output_bench tests/voice_output_bench.cpp)
target_link_libraries(syd_voice_output_bench PRIVATE syd_core)
