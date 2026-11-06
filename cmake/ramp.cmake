# The parameter ramp (src/core/param_ramp.h) and its slots on the chain. Included from
# the top-level CMakeLists.txt after syd_core and enable_testing().

target_sources(syd_core PRIVATE
    src/core/param_ramp.cpp
    src/core/chain_ramps.cpp)

# Queue arithmetic against the reference vectors in tests/vectors/ramp/.
add_executable(syd_ramp_tests tests/ramp_tests.cpp)
target_link_libraries(syd_ramp_tests PRIVATE syd_core)
target_compile_definitions(syd_ramp_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME ramp_tests COMMAND syd_ramp_tests)
