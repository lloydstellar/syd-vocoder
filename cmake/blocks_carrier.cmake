# Carrier-side Nord modules (oscillators, noise, control-rate modules, detectors) and
# their tests. Included from CMakeLists.txt after syd_core is defined. The sources are
# added to syd_core; nothing here is wired into the chain or the plugin yet.

target_sources(syd_core PRIVATE
    src/core/osc_kernels.cpp
    src/core/oscillators.cpp
    src/core/noise.cpp
    src/core/control_modules.cpp
    src/core/env_follower.cpp)

# Bit-exact tests against the reference vectors in tests/vectors/carrier/.
add_executable(syd_carrier_tests tests/carrier_tests.cpp)
target_link_libraries(syd_carrier_tests PRIVATE syd_core)
target_compile_definitions(syd_carrier_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME carrier_tests COMMAND syd_carrier_tests)

# CPU cost per instance of each module (not a test): build/syd_carrier_bench
add_executable(syd_carrier_bench tests/carrier_bench.cpp)
target_link_libraries(syd_carrier_bench PRIVATE syd_core)
