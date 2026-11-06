# Modules of the candidate "Try:" presets: OscSlvE,
# Sample&Hold, LogicInv, GainControl, 4-1Switch, FormantOsc. Included from
# CMakeLists.txt after syd_core is defined.

target_sources(syd_core PRIVATE src/core/candidate_modules.cpp)

# Bit-exact tests against the reference vectors in tests/vectors/candidates/.
add_executable(syd_candidate_block_tests tests/candidate_block_tests.cpp)
target_link_libraries(syd_candidate_block_tests PRIVATE syd_core)
target_compile_definitions(syd_candidate_block_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME candidate_block_tests COMMAND syd_candidate_block_tests)
