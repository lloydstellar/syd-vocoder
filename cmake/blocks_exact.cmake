# Modules added for the exact presets: DrumSynth (type 58);
# RingMod is in effects.cpp and ModEnv in adsr.cpp. Included from CMakeLists.txt after
# syd_core is defined.

target_sources(syd_core PRIVATE src/core/drum_synth.cpp)

# Bit-exact tests against the reference vectors in tests/vectors/exact/.
add_executable(syd_exact_block_tests tests/exact_block_tests.cpp)
target_link_libraries(syd_exact_block_tests PRIVATE syd_core)
target_compile_definitions(syd_exact_block_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME exact_block_tests COMMAND syd_exact_block_tests)
